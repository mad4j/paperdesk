// Foto del giorno di National Geographic. Dalla pagina del sito si leggono l'indirizzo
// dell'immagine di anteprima (og:image) e il titolo (og:title); l'immagine si scarica gia'
// ridimensionata dalla CDN, si decodifica (e' un JPEG progressivo, che il decoder di M5EPD
// non legge: serve stb_image), si porta a 16 grigi con dithering e si salva in flash.

#include <esp_heap_caps.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_FAILURE_STRINGS
#define STBI_MAX_DIMENSIONS 1024
#define STBI_MALLOC(sz) heap_caps_malloc(sz, MALLOC_CAP_SPIRAM)
#define STBI_REALLOC(p, sz) heap_caps_realloc(p, sz, MALLOC_CAP_SPIRAM)
#define STBI_FREE(p) heap_caps_free(p)
#include "stb_image.h"

#include "photo.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "net.h"
#include "news.h"
#include "power.h"
#include "psram_sink.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"

RTC_DATA_ATTR int32_t minutesToPhoto = 0;

static const char* PHOTO_FILE = "/photo.bin";
static const size_t MAX_PAGE_BYTES = 120000;   // og:title e og:image stanno nei primi ~15 KB
static const size_t MAX_JPEG_BYTES = 900 * 1024;
static const int PHOTO_FORMAT = 2;  // cambia quando cambia come si salva la foto

// File: intestazione con le dimensioni e poi le righe a 4 bit per pixel, come il canvas
// (il pixel pari e' nel nibble alto); la larghezza e' sempre pari.
struct PhotoHeader {
  uint16_t w, h;
};

static RTC_DATA_ATTR bool havePhoto = false;
static RTC_DATA_ATTR int32_t photoDay = 0;  // giorno (aaaammgg) dell'ultimo controllo

static int32_t today() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  return d.year * 10000 + d.mon * 100 + d.day;
}

void photoInit() {
  // formato 2: foto a tutto schermo con orientamento; le foto salvate prima si riscaricano
  havePhoto = prefs.getBool("phave", false) && prefs.getInt("pfmt", 0) == PHOTO_FORMAT;
  photoDay = prefs.getInt("pday", 0);
}

bool photoAvailable() {
  return havePhoto;
}

bool photoIsToday() {
  return havePhoto && photoDay == today();
}

String photoTitle() {
  return prefs.getString("ptitle", "");
}

bool photoDue() {
  if (wifiSsid.length() == 0 || lowBattery || !rtcPlausible() || minutesToPhoto > 0) {
    return false;
  }
  // come le notizie, sulle altre pagine a tutto schermo il WiFi non si accende
  if (currentPage == PAGE_ART || currentPage == PAGE_CALENDAR) return false;
  if (!havePhoto) return true;
  rtc_time_t t;
  M5.RTC.getTime(&t);
  return photoDay != today() && t.hour >= PHOTO_UPDATE_HOUR;
}

// ---------------------------------------------------------------------
//  Pagina del sito: indirizzo dell'immagine e titolo
// ---------------------------------------------------------------------

bool httpBeginGet(HTTPClient& http, WiFiClientSecure& client, const String& url) {
  // Contenuto pubblico e non sensibile: niente verifica del certificato (come per Fortune).
  client.setInsecure();
  http.setTimeout(15000);
  http.setUserAgent("PaperDesk/1.0");
  http.useHTTP10(true);  // niente risposta "chunked"
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  return http.begin(client, url) && http.GET() == HTTP_CODE_OK;
}

// Valore dell'attributo content del primo <meta> che contiene `marker`.
static bool extractMeta(const String& buf, const char* marker, String& out) {
  int a = buf.indexOf(marker);
  if (a < 0) return false;
  a += strlen(marker);
  int b = buf.indexOf('"', a);
  if (b < 0) return false;
  out = buf.substring(a, b);
  return true;
}

// Legge la pagina in streaming fermandosi appena trovati i due meta (la pagina e' di
// ~185 KB, ma stanno all'inizio). Il titolo e' facoltativo.
static bool fetchPageMeta(String& imageUrl, String& title) {
  WiFiClientSecure client;
  HTTPClient http;
  bool found = false;
  if (httpBeginGet(http, client, PHOTO_URL)) {
    WiFiClient* stream = http.getStreamPtr();
    String buf;
    buf.reserve(8192);
    bool gotImage = false, gotTitle = false;
    size_t total = 0;
    uint32_t t0 = millis();
    uint8_t chunk[512];
    while (!(gotImage && gotTitle) && total < MAX_PAGE_BYTES && millis() - t0 < 20000 &&
           (stream->connected() || stream->available())) {
      int avail = stream->available();
      if (avail <= 0) {
        delay(10);
        continue;
      }
      int got = stream->read(chunk, min(avail, (int)sizeof(chunk)));
      if (got <= 0) continue;
      total += got;
      buf.concat((const char*)chunk, got);
      if (!gotImage) gotImage = extractMeta(buf, "property=\"og:image\" content=\"", imageUrl);
      if (!gotTitle) gotTitle = extractMeta(buf, "property=\"og:title\" content=\"", title);
      if (buf.length() > 16384) buf.remove(0, buf.length() - 4096);
    }
    found = gotImage && imageUrl.startsWith("http");
  }
  http.end();
  return found;
}

// "Moonlight Glow | Nat Geo Photo of the Day" -> "Moonlight Glow"
static String cleanTitle(const String& raw) {
  String t = decodeText(raw);
  int bar = t.indexOf(" | ");
  if (bar > 0) t = t.substring(0, bar);
  while (t.length() > 100) {  // taglio sul bordo di un carattere UTF-8
    size_t cut = 100;
    while (cut > 0 && ((uint8_t)t[cut] & 0xC0) == 0x80) cut--;
    t = t.substring(0, cut);
  }
  return t;
}

// ---------------------------------------------------------------------
//  Immagine: da JPEG a 16 grigi con dithering (Floyd-Steinberg)
// ---------------------------------------------------------------------

// Stira i livelli tra l'1% e il 99% dell'istogramma: le foto spesso non usano tutta la scala
// e sull'e-ink, con soli 16 grigi, risulterebbero spente.
static void buildLevels(const uint8_t* gray, size_t count, uint8_t lut[256]) {
  uint32_t hist[256] = {0};
  for (size_t i = 0; i < count; i++) hist[gray[i]]++;
  uint32_t lowCut = count / 100, acc = 0;
  int lo = 0, hi = 255;
  for (int v = 0; v < 256; v++) {
    acc += hist[v];
    if (acc > lowCut) {
      lo = v;
      break;
    }
  }
  acc = 0;
  for (int v = 255; v >= 0; v--) {
    acc += hist[v];
    if (acc > lowCut) {
      hi = v;
      break;
    }
  }
  if (hi - lo < 32) hi = min(255, lo + 32);
  for (int v = 0; v < 256; v++) {
    lut[v] = v <= lo ? 0 : v >= hi ? 255 : (uint8_t)((v - lo) * 255 / (hi - lo));
  }
}

// Scrive su `f` l'immagine a 4 bit. `stride` e' la larghezza dei dati in `gray`, `w` quella
// (pari) da salvare.
static bool writeDithered(File& f, const uint8_t* gray, int stride, int w, int h) {
  uint8_t lut[256];
  buildLevels(gray, (size_t)stride * h, lut);

  PhotoHeader hd = {(uint16_t)w, (uint16_t)h};
  if (f.write((const uint8_t*)&hd, sizeof(hd)) != sizeof(hd)) return false;

  // l'errore si propaga ai vicini a destra e alla riga sotto (pesi 7, 3, 5, 1 su 16);
  // i vettori hanno un elemento di margine per lato
  int16_t* errBuf = (int16_t*)calloc(2 * (w + 2), sizeof(int16_t));
  if (!errBuf) return false;
  int16_t* cur = errBuf;
  int16_t* next = errBuf + (w + 2);
  uint8_t row[W / 2];

  bool ok = true;
  for (int y = 0; y < h && ok; y++) {
    const uint8_t* src = gray + (size_t)y * stride;
    int carry = 0;
    for (int x = 0; x < w; x++) {
      int v = constrain(lut[src[x]] + carry + cur[x + 1], 0, 255);
      int level = min((v + 8) / 17, 15);  // 0 = bianco ... 15 = nero nel canvas: si inverte
      int e = v - level * 17;
      carry = e * 7 / 16;
      next[x] += e * 3 / 16;
      next[x + 1] += e * 5 / 16;
      next[x + 2] += e / 16;
      uint8_t px = 15 - level;
      if (x & 1) row[x >> 1] |= px;
      else row[x >> 1] = px << 4;
    }
    ok = f.write(row, w / 2) == (size_t)(w / 2);
    int16_t* tmp = cur;
    cur = next;
    next = tmp;
    memset(next, 0, (w + 2) * sizeof(int16_t));
  }
  free(errBuf);
  return ok;
}

bool storeDitheredImage(const char* file, const uint8_t* gray, int stride, int w, int h) {
  if (!LittleFS.begin(true)) return false;
  const String tmp = String(file) + ".tmp";
  bool ok = false;
  File f = LittleFS.open(tmp, "w");
  if (f) {
    ok = writeDithered(f, gray, stride, w, h);
    f.close();
  }
  if (ok) {
    LittleFS.remove(file);
    ok = LittleFS.rename(tmp, file);
  }
  if (!ok) LittleFS.remove(tmp);
  LittleFS.end();
  return ok;
}

// `maxW` x `maxH` e' il riquadro in cui deve stare l'immagine; `portrait` dice se e' verticale.
static bool convertAndStore(const char* jpeg, size_t len, int maxW, int maxH, bool& portrait) {
  int w = 0, h = 0, comp = 0;
  uint8_t* gray = stbi_load_from_memory((const uint8_t*)jpeg, (int)len, &w, &h, &comp, 1);
  if (!gray) return false;

  bool ok = false;
  const int outW = w & ~1;
  if (outW >= 2 && h >= 1 && outW <= maxW && h <= maxH) {
    ok = storeDitheredImage(PHOTO_FILE, gray, w, outW, h);
    portrait = h > outW;
  }
  stbi_image_free(gray);
  return ok;
}

// Scarica `baseUrl` ridimensionata nel riquadro `boxW` x `boxH` (la CDN mantiene le
// proporzioni). Il contenuto e' in `sink`.
static bool fetchImage(const String& baseUrl, int boxW, int boxH, PsramSink& sink) {
  String url = baseUrl + (baseUrl.indexOf('?') >= 0 ? '&' : '?') + "w=" + boxW + "&h=" + boxH;
  WiFiClientSecure client;
  HTTPClient http;
  bool got = false;
  if (httpBeginGet(http, client, url)) {
    int size = http.getSize();
    if (size <= (int)MAX_JPEG_BYTES) {
      int n = http.writeToStream(&sink);
      got = n > 0 && !sink.overflow && sink.buf && (size < 0 || n == size);
    }
  }
  http.end();
  return got;
}

// Foto verticale (piu' alta che larga)? Lo si capisce da una miniatura, perche' le misure
// dichiarate dalla pagina non sono affidabili. In caso di dubbio: orizzontale.
static bool probePortrait(const String& baseUrl) {
  PsramSink sink(64 * 1024);
  int w = 0, h = 0, comp = 0;
  return fetchImage(baseUrl, 64, 64, sink) &&
         stbi_info_from_memory((const uint8_t*)sink.buf, (int)sink.len, &w, &h, &comp) && h > w;
}

// Scarica l'immagine gia' ridotta alla misura dello schermo e la salva: orizzontale nel
// rettangolo W x H, verticale in H x W sul canvas verticale.
static bool downloadPhoto(const String& baseUrl, bool& portrait) {
  const bool wantPortrait = probePortrait(baseUrl);
  const int boxW = wantPortrait ? H : W;
  const int boxH = wantPortrait ? W : H;
  PsramSink sink(MAX_JPEG_BYTES);
  bool got = fetchImage(baseUrl, boxW, boxH, sink);
  wifiOff();  // la decodifica e' lunga: la radio non serve piu'
  return got && convertAndStore(sink.buf, sink.len, boxW, boxH, portrait);
}

bool photoRefresh() {
  bool ok = false, changed = false;
  if (wifiConnect()) {
    String url, title;
    if (fetchPageMeta(url, title)) {
      bool portrait = false;
      if (havePhoto && url == prefs.getString("purl", "")) {
        ok = true;  // e' sempre quella: nessun download
      } else {
        syncTask = SYNC_PHOTO;
        renderHeader();  // l'icona della foto per tutta la durata (lunga) del download
        if (downloadPhoto(url, portrait)) {
          prefs.putString("purl", url);
          prefs.putString("ptitle", title.length() > 0 ? cleanTitle(title) : String("Foto del giorno"));
          prefs.putBool("pport", portrait);
          prefs.putInt("pfmt", PHOTO_FORMAT);
          prefs.putBool("phave", true);
          havePhoto = true;
          ok = changed = true;
        }
      }
    }
  }
  wifiOff();
  if (ok) {
    photoDay = today();
    prefs.putInt("pday", photoDay);
    minutesToPhoto = 0;
  } else {
    minutesToPhoto = 60;
  }
  return changed;
}

bool photoIsPortrait() {
  return havePhoto && prefs.getBool("pport", false);
}

// Disegna l'immagine salvata in `file` sul canvas di `cw` x `ch` pixel, centrata (o con il
// bordo superiore a `top`, se >= 0). Con `fillMargins` i margini prendono il grigio medio
// del suo bordo.
bool drawStoredImage(const char* file, int cw, int ch, int top, bool fillMargins) {
  bool ok = false;
  if (LittleFS.begin(true)) {
    File f = LittleFS.open(file, "r");
    uint8_t* fb = (uint8_t*)canvas.frameBuffer(0);
    PhotoHeader hd;
    if (f && fb && f.read((uint8_t*)&hd, sizeof(hd)) == sizeof(hd) && hd.w >= 2 &&
        hd.w <= cw && hd.h >= 1 && hd.h <= ch && (hd.w & 1) == 0 &&
        f.size() == sizeof(hd) + (size_t)(hd.w / 2) * hd.h) {
      const int x0 = ((cw - hd.w) / 2) & ~1;  // pari: si scrivono byte interi
      const int y0 = top >= 0 ? top : (ch - hd.h) / 2;
      ok = true;
      uint32_t sum = 0, count = 0;  // grigio medio del bordo della foto
      for (int y = 0; y < hd.h && ok; y++) {
        uint8_t* row = fb + (size_t)(y0 + y) * (cw / 2) + x0 / 2;
        ok = f.read(row, hd.w / 2) == (size_t)(hd.w / 2);
        if (!ok) break;
        if (y == 0 || y == hd.h - 1) {
          for (int i = 0; i < hd.w / 2; i++) sum += (row[i] >> 4) + (row[i] & 0x0F);
          count += hd.w;
        } else {
          sum += (row[0] >> 4) + (row[hd.w / 2 - 1] & 0x0F);
          count += 2;
        }
      }
      if (ok && fillMargins && count > 0) {
        // i margini non coperti dalla foto prendono il colore del suo bordo
        const uint8_t bg = (sum + count / 2) / count;
        const int right = cw - x0 - hd.w, bottom = ch - y0 - hd.h;
        if (y0 > 0) canvas.fillRect(0, 0, cw, y0, bg);
        if (bottom > 0) canvas.fillRect(0, y0 + hd.h, cw, bottom, bg);
        if (x0 > 0) canvas.fillRect(0, y0, x0, hd.h, bg);
        if (right > 0) canvas.fillRect(x0 + hd.w, y0, right, hd.h, bg);
      }
    }
    if (f) f.close();
    LittleFS.end();
  }
  return ok;
}

static bool photoDraw(int cw, int ch) {
  return havePhoto && drawStoredImage(PHOTO_FILE, cw, ch, -1, true);
}

// Foto a tutto schermo con titolo e fonte in un'etichetta in basso a sinistra, sopra
// l'immagine. Con `portrait` il canvas e' quello verticale (beginPortrait()).
void drawPhotoPanel(bool portrait) {
  const int cw = portrait ? H : W, ch = portrait ? W : H;
  if (!photoDraw(cw, ch)) {
    drawText("Foto del giorno", cw / 2, ch / 2 - 40, MC_DATUM, FS_QUOTE_M, C_TEXT, 0);
    drawText(wifiSsid.length() == 0 ? "Configura il WiFi (tasto centrale 2 s)"
                                    : "Si scarica appena possibile",
             cw / 2, ch / 2 + 10, MC_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
    return;
  }

  String title = photoTitle();
  if (title.length() == 0) return;
  const char* source = "National Geographic";
  const int margin = 14, padX = 14, boxH = 66;
  const int maxTextW = cw - 2 * margin - 2 * padX;
  String line;
  if (wrapText(title, FS_DATE, maxTextW, &line, 1) == 0) return;
  const int textW = max(estimateTextWidth(line, FS_DATE), estimateTextWidth(source, FS_SMALL));
  const int boxW = min(textW + 2 * padX, cw - 2 * margin);
  const int x = margin, y = ch - margin - boxH;
  canvas.fillRoundRect(x, y, boxW, boxH, 10, 0);
  canvas.drawRoundRect(x, y, boxW, boxH, 10, C_BORDER);
  drawText(line.c_str(), x + padX, y + 8, TL_DATUM, FS_DATE, C_TEXT, 0);
  drawText(source, x + padX, y + 40, TL_DATUM, FS_SMALL, C_TEXT_SOFT, 0);
}
