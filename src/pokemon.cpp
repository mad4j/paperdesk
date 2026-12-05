// Carta Pokemon casuale. L'API di TCGdex restituisce una carta a caso (JSON con nome, serie,
// numero, rarita' e indirizzo base dell'immagine); l'immagine si scarica in JPEG (600 x 825),
// si riduce per stare nello schermo verticale, si porta a 16 grigi con dithering e si salva
// in flash.

#include "pokemon.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <M5EPD.h>
#include <esp_heap_caps.h>

#define STBI_NO_STDIO
#include "stb_image.h"  // solo le dichiarazioni: l'implementazione e' in photo.cpp

#include "config.h"
#include "display.h"
#include "net.h"
#include "photo.h"
#include "power.h"
#include "psram_sink.h"
#include "storage.h"
#include "ui.h"

RTC_DATA_ATTR int32_t minutesToPokemon = 0;

static RTC_DATA_ATTR bool wanted = false;  // si e' aperta la pagina e manca una carta nuova

static const char* CARD_FILE = "/pokemon.bin";
static const size_t MAX_JSON_BYTES = 32 * 1024;
static const size_t MAX_JPEG_BYTES = 400 * 1024;
static const int CARD_ATTEMPTS = 4;      // alcune carte non hanno l'immagine: se ne prova un'altra
static const uint32_t SETTLE_MS = 2500;  // scorrendo le pagine si attende che ci si fermi
static const int CARD_TOP = 16;
static const int CARD_MAX_W = H;    // il canvas verticale e' largo H pixel
static const int CARD_MAX_H = 800;  // sotto restano le righe di testo

static uint32_t settleUntil = 0;
static RTC_DATA_ATTR bool failed = false;  // l'ultimo download di questa visita e' fallito

void pokemonVisit() {
  wanted = true;
  failed = false;
  minutesToPokemon = 0;
  settleUntil = millis() + SETTLE_MS;
}

// Finche' la carta nuova e' in arrivo la pagina mostra l'icona, non la carta precedente.
static bool downloadPending() {
  return wanted && !failed && wifiSsid.length() > 0 && !lowBattery;
}

bool pokemonDue() {
  if (!wanted || currentPage != PAGE_POKEMON || wifiSsid.length() == 0 || lowBattery ||
      minutesToPokemon > 0) {
    return false;
  }
  return (int32_t)(millis() - settleUntil) >= 0;
}

// ---------------------------------------------------------------------
//  JSON della carta
// ---------------------------------------------------------------------

static const int NO_TREND = 9999;  // valore salvato quando manca la media a 30 giorni

struct Card {
  String name, setName, number, rarity, imageUrl, price;
  int trendPct = NO_TREND;
};

static void appendUtf8(String& out, uint32_t cp) {
  if (cp < 0x80) {
    out += (char)cp;
  } else if (cp < 0x800) {
    out += (char)(0xC0 | (cp >> 6));
    out += (char)(0x80 | (cp & 0x3F));
  } else {
    out += (char)(0xE0 | (cp >> 12));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  }
}

// Valore (stringa) di `key` cercato a partire da `from`.
static bool jsonString(const String& json, int from, const char* key, String& out) {
  const String needle = String("\"") + key + "\":\"";
  int a = json.indexOf(needle, from);
  if (a < 0) return false;
  out = "";
  for (int i = a + needle.length(); i < (int)json.length(); i++) {
    char c = json[i];
    if (c == '"') return true;
    if (c == '\\' && i + 1 < (int)json.length()) {
      char e = json[++i];
      if (e == 'u' && i + 4 < (int)json.length()) {
        appendUtf8(out, strtoul(json.substring(i + 1, i + 5).c_str(), nullptr, 16));
        i += 4;
      } else if (e == 'n' || e == 't') {
        out += ' ';
      } else {
        out += e;  // \" \\ \/
      }
    } else {
      out += c;
    }
  }
  return false;
}

// Valore numerico di `key` cercato a partire da `from` (non deve essere null).
static bool jsonNumber(const String& json, int from, const char* key, float& out) {
  const String needle = String("\"") + key + "\":";
  int a = json.indexOf(needle, from);
  if (a < 0) return false;
  a += needle.length();
  if (a >= (int)json.length() || !(isdigit(json[a]) || json[a] == '-')) return false;
  out = json.substring(a, a + 12).toFloat();
  return true;
}

// Quotazione Cardmarket in euro (tendenza, altrimenti media), es. "12,50 €"; vuota se manca.
// `trendPct` e' la variazione percentuale rispetto alla media degli ultimi 30 giorni
// (NO_TREND se non c'e' il dato). Il "pricing" della carta e' l'ultimo del JSON: i
// precedenti sono quelli delle varianti.
static String cardmarketPrice(const String& json, int& trendPct) {
  trendPct = NO_TREND;
  const int pricingAt = json.lastIndexOf("\"pricing\":");
  if (pricingAt < 0) return "";
  const int cmAt = json.indexOf("\"cardmarket\":{", pricingAt);
  if (cmAt < 0) return "";
  const int cmEnd = json.indexOf('}', cmAt);
  const String cm = json.substring(cmAt, cmEnd < 0 ? json.length() : cmEnd);
  String unit;
  float value, avg30;
  if (!jsonString(cm, 0, "unit", unit) || unit != "EUR") return "";
  if (!jsonNumber(cm, 0, "trend", value) && !jsonNumber(cm, 0, "avg", value)) return "";
  if (value <= 0) return "";
  if (jsonNumber(cm, 0, "avg30", avg30) && avg30 > 0) {
    trendPct = constrain((int)lroundf((value - avg30) / avg30 * 100), -999, 999);
  }
  String price = String(value, 2);
  price.replace('.', ',');
  return price + " €";
}

static bool fetchRandomCard(Card& card) {
  WiFiClientSecure client;
  HTTPClient http;
  String json;
  if (httpBeginGet(http, client, POKEMON_URL)) {
    int size = http.getSize();
    if (size <= (int)MAX_JSON_BYTES) json = http.getString();
  }
  http.end();
  if (json.length() == 0 || json.length() > MAX_JSON_BYTES) return false;

  // nome, numero e immagine vengono prima del blocco "set" (che ha un altro "name")
  String image;
  if (!jsonString(json, 0, "image", image) || !image.startsWith("http")) return false;
  if (!jsonString(json, 0, "name", card.name)) return false;
  jsonString(json, 0, "localId", card.number);
  jsonString(json, 0, "rarity", card.rarity);
  const int setAt = json.indexOf("\"set\":{");
  if (setAt >= 0) jsonString(json, setAt, "name", card.setName);
  card.price = cardmarketPrice(json, card.trendPct);
  card.imageUrl = image + "/high.jpg";
  return true;
}

// ---------------------------------------------------------------------
//  Immagine
// ---------------------------------------------------------------------

// Riduce `src` a `dw` x `dh` con la media dei pixel coperti da ciascun pixel di arrivo.
static uint8_t* scaleBox(const uint8_t* src, int sw, int sh, int dw, int dh) {
  uint8_t* dst = (uint8_t*)heap_caps_malloc((size_t)dw * dh, MALLOC_CAP_SPIRAM);
  if (!dst) return nullptr;
  for (int y = 0; y < dh; y++) {
    const int sy0 = (int)((int64_t)y * sh / dh);
    const int sy1 = max(sy0 + 1, (int)((int64_t)(y + 1) * sh / dh));
    for (int x = 0; x < dw; x++) {
      const int sx0 = (int)((int64_t)x * sw / dw);
      const int sx1 = max(sx0 + 1, (int)((int64_t)(x + 1) * sw / dw));
      uint32_t sum = 0;
      for (int sy = sy0; sy < sy1; sy++) {
        const uint8_t* row = src + (size_t)sy * sw;
        for (int sx = sx0; sx < sx1; sx++) sum += row[sx];
      }
      dst[(size_t)y * dw + x] = sum / ((sy1 - sy0) * (sx1 - sx0));
    }
  }
  return dst;
}

// Le carte con gli angoli arrotondati hanno nel JPEG gli angoli neri, con il bordo sfumato:
// si portano a bianco, come lo sfondo della pagina. In ogni angolo scuro, fuori da un quarto
// di cerchio piu' largo di quello reale (circa il 4% della larghezza), ogni pixel e' una
// miscela tra il nero dell'angolo e il bordo della carta: si stima la parte di carta e il
// resto diventa bianco. Dove c'e' solo bordo (parte = 1) il pixel non cambia, come nelle
// carte con gli angoli quadrati, che hanno gia' l'angolo chiaro.
static void whitenRoundedCorners(uint8_t* gray, int w, int h) {
  const int R = min(max(8, w * 7 / 100), min(w, h) / 2);
  for (int corner = 0; corner < 4; corner++) {
    const bool right = corner & 1, bottom = corner & 2;
    auto at = [&](int dx, int dy) -> uint8_t& {
      return gray[(size_t)(bottom ? h - 1 - dy : dy) * w + (right ? w - 1 - dx : dx)];
    };
    const int base = at(0, 0);
    const int edge = at(min(R + 4, w - 1), min(3, h - 1));  // bordo della carta, dopo l'arco
    if (base > 60 || edge - base < 40) continue;
    for (int dy = 0; dy < R; dy++) {
      for (int dx = 0; dx < R; dx++) {
        const float ex = dx + 0.5f - R, ey = dy + 0.5f - R;
        if (ex * ex + ey * ey <= (float)R * R) continue;
        uint8_t& px = at(dx, dy);
        const int part = constrain((px - base) * 256 / (edge - base), 0, 256);
        const int mixed = 255 - part * (255 - edge) / 256;  // carta di grigio `edge` su bianco
        if (mixed > px) px = min(mixed, 255);
      }
    }
  }
}

static bool convertAndStore(const char* jpeg, size_t len) {
  int w = 0, h = 0, comp = 0;
  uint8_t* gray = stbi_load_from_memory((const uint8_t*)jpeg, (int)len, &w, &h, &comp, 1);
  if (!gray) return false;

  bool ok = false;
  if (w >= 2 && h >= 1) {
    whitenRoundedCorners(gray, w, h);
    int dw = w, dh = h;
    if ((int64_t)w * CARD_MAX_H > (int64_t)h * CARD_MAX_W) {
      if (w > CARD_MAX_W) {
        dw = CARD_MAX_W;
        dh = (int)((int64_t)h * CARD_MAX_W / w);
      }
    } else if (h > CARD_MAX_H) {
      dh = CARD_MAX_H;
      dw = (int)((int64_t)w * CARD_MAX_H / h);
    }
    dw = max(2, dw & ~1);
    dh = max(1, dh);
    if (dw == w && dh == h) {
      ok = storeDitheredImage(CARD_FILE, gray, w, dw, dh);
    } else if (uint8_t* scaled = scaleBox(gray, w, h, dw, dh)) {
      ok = storeDitheredImage(CARD_FILE, scaled, dw, dw, dh);
      heap_caps_free(scaled);
    }
  }
  stbi_image_free(gray);
  return ok;
}

static bool downloadCard(const Card& card) {
  PsramSink sink(MAX_JPEG_BYTES);
  WiFiClientSecure client;
  HTTPClient http;
  bool got = false;
  if (httpBeginGet(http, client, card.imageUrl)) {
    int size = http.getSize();
    if (size <= (int)MAX_JPEG_BYTES) {
      int n = http.writeToStream(&sink);
      got = n > 0 && !sink.overflow && sink.buf && (size < 0 || n == size);
    }
  }
  http.end();
  return got && convertAndStore(sink.buf, sink.len);
}

bool pokemonRefresh() {
  bool ok = false;
  const bool iconShown = downloadPending();
  if (wifiConnect()) {
    for (int i = 0; i < CARD_ATTEMPTS && !ok; i++) {
      Card card;
      if (fetchRandomCard(card) && downloadCard(card)) {
        prefs.putString("pkname", card.name);
        prefs.putString("pkset", card.setName);
        prefs.putString("pknum", card.number);
        prefs.putString("pkrar", card.rarity);
        prefs.putString("pkprice", card.price);
        prefs.putInt("pktrend", card.trendPct);
        prefs.putBool("pkhave", true);
        ok = true;
      }
    }
  }
  wifiOff();
  if (ok) {
    wanted = false;
    minutesToPokemon = 0;
  } else {
    failed = true;
    minutesToPokemon = 5;
  }
  return ok || iconShown;  // se il download fallisce l'icona lascia il posto alla carta precedente
}

// ---------------------------------------------------------------------
//  Pagina
// ---------------------------------------------------------------------

static void drawMessage(int cw, int ch) {
  drawText("Carta Pokémon", cw / 2, ch / 2 - 40, MC_DATUM, FS_QUOTE_M, C_TEXT, 0);
  drawText(wifiSsid.length() == 0 ? "Configura il WiFi (tasto centrale 2 s)"
                                  : "Si scarica appena possibile",
           cw / 2, ch / 2 + 10, MC_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
}

// Pokeball: meta' alta grigia, meta' bassa bianca, fascia e bottone centrali scuri.
static void drawPokeball(int cx, int cy, int r) {
  const float band = r * 0.09f, ring = r * 0.12f, button = r * 0.30f, buttonIn = r * 0.20f;
  for (int py = -r - 1; py <= r; py++) {
    for (int px = -r - 1; px <= r; px++) {
      float dx = px + 0.5f, dy = py + 0.5f;
      float d = sqrtf(dx * dx + dy * dy);
      float cov = fminf(1.0f, fmaxf(0.0f, r + 0.5f - d));
      if (cov <= 0) continue;
      uint8_t level;
      if (d > r - ring || fabsf(dy) < band || d < button) level = 15;
      else level = dy < 0 ? 9 : 0;
      if (d < buttonIn) level = 0;
      level = lroundf(level * cov);
      if (level > 0) canvas.drawPixel(cx + px, cy + py, level);
    }
  }
}

// Prezzo centrato in `cx` seguito dall'andamento rispetto alla media a 30 giorni: triangolo
// verso l'alto o il basso e variazione percentuale (un trattino se e' sotto l'1%).
static void drawPrice(int cx, int y, const String& price, int trendPct) {
  if (trendPct == NO_TREND) {
    drawText(price.c_str(), cx, y, TC_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
    return;
  }
  const int dir = trendPct >= 1 ? 1 : (trendPct <= -1 ? -1 : 0);
  char pct[16];
  if (dir == 0) snprintf(pct, sizeof(pct), "stabile");
  else snprintf(pct, sizeof(pct), "%+d%%", trendPct);
  const String suffix = String(pct) + " in 30 g";
  const int icon = 14, gap = 14, inner = 7;
  const int total = estimateTextWidth(price, FS_LABEL) + gap + icon + inner +
                    estimateTextWidth(suffix, FS_LABEL);
  int x = cx - total / 2;
  x += drawText(price.c_str(), x, y, TL_DATUM, FS_LABEL, C_TEXT_SOFT, 0) + gap;
  const int mid = y + FS_LABEL / 2 + 3;  // centro verticale delle cifre
  if (dir > 0) canvas.fillTriangle(x, mid + 6, x + icon, mid + 6, x + icon / 2, mid - 7, C_TEXT);
  else if (dir < 0) canvas.fillTriangle(x, mid - 6, x + icon, mid - 6, x + icon / 2, mid + 7, C_TEXT);
  else canvas.fillRect(x, mid - 1, icon, 3, C_TEXT);
  drawText(suffix.c_str(), x + icon + inner, y, TL_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
}

void drawPokemonPanel(bool portrait) {
  const int cw = portrait ? H : W, ch = portrait ? W : H;
  if (downloadPending()) {
    drawPokeball(cw / 2, ch / 2, 110);
    return;
  }
  if (!portrait || !prefs.getBool("pkhave", false) ||
      !drawStoredImage(CARD_FILE, cw, ch, CARD_TOP, false)) {
    drawMessage(cw, ch);
    return;
  }

  // Lo spazio sotto la carta (circa 200 px) ospita il nome in grande e tre righe piccole;
  // senza prezzo le righe scendono per restare centrate.
  const int maxW = cw - 40;
  const String price = prefs.getString("pkprice", "");
  const int shift = price.length() > 0 ? 0 : 15;
  String line;

  const String name = prefs.getString("pkname", "");
  uint16_t nameSize = FS_CARD_NAME;
  if (estimateTextWidth(name, nameSize) > maxW) nameSize = FS_QUOTE_L;
  if (estimateTextWidth(name, nameSize) > maxW) nameSize = FS_QUOTE_M;
  if (wrapText(name, nameSize, maxW, &line, 1) > 0) {
    drawText(line.c_str(), cw / 2, ch - 188 + shift, TC_DATUM, nameSize, C_TEXT, 0);
  }

  String info = prefs.getString("pkset", "");
  const String number = prefs.getString("pknum", "");
  if (number.length() > 0) info += (info.length() > 0 ? " · #" : "#") + number;
  if (wrapText(info, FS_LABEL, maxW, &line, 1) > 0) {
    drawText(line.c_str(), cw / 2, ch - 128 + shift, TC_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
  }

  const String rarity = prefs.getString("pkrar", "");
  if (wrapText(rarity, FS_LABEL, maxW, &line, 1) > 0) {
    drawText(line.c_str(), cw / 2, ch - 98 + shift, TC_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
  }

  if (price.length() > 0) drawPrice(cw / 2, ch - 68, price, prefs.getInt("pktrend", NO_TREND));
}
