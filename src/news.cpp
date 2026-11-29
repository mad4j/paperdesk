#include "news.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <M5EPD.h>
#include "config.h"
#include "net.h"
#include "power.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"

RTC_DATA_ATTR int32_t minutesToNews = 0;

static const size_t MAX_TITLE_BYTES = 200;
static const size_t MAX_FEED_BYTES = 300000;  // oltre non si legge: servono pochi titoli

static String titles[NEWS_MAX_ITEMS];
static int count = -1;  // -1 = ancora da caricare dalla NVS
static int updatedMin = -1;

// La RAM non sopravvive al deep sleep: i titoli si rileggono dalla NVS quando servono.
static void ensureLoaded() {
  if (count >= 0) return;
  count = 0;
  updatedMin = prefs.getInt("newsT", -1);
  String all = prefs.getString("news", "");
  int pos = 0;
  while (count < NEWS_MAX_ITEMS && pos < (int)all.length()) {
    int nl = all.indexOf('\n', pos);
    if (nl < 0) nl = all.length();
    if (nl > pos) titles[count++] = all.substring(pos, nl);
    pos = nl + 1;
  }
}

int newsCount() {
  ensureLoaded();
  return count;
}

const String& newsTitle(int i) {
  ensureLoaded();
  return titles[i];
}

int newsUpdatedMinute() {
  ensureLoaded();
  return updatedMin;
}

bool newsDue() {
  // sulle pagine a tutto schermo (Arte, Calendario, Foto) non si accende il WiFi per le
  // notizie: il download slitta al ritorno su Home o Notizie
  if (currentPage == PAGE_ART || currentPage == PAGE_CALENDAR || currentPage == PAGE_PHOTO) {
    return false;
  }
  return wifiSsid.length() > 0 && !lowBattery && rtcPlausible() && minutesToNews <= 0;
}

static void appendUtf8(String& out, uint32_t cp) {
  if (cp == 0xA0) cp = ' ';
  if (cp < 0x20 || cp >= 0x10000) return;  // controlli ed emoji: il font non li ha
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

// Sostituisce le entita' XML/HTML piu' comuni (nominali e numeriche) e raccoglie gli spazi.
String decodeText(const String& in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '&') {
      int semi = in.indexOf(';', i);
      if (semi > 0 && semi - (int)i <= 10) {
        String ent = in.substring(i + 1, semi);
        uint32_t cp = 0;
        if (ent == "amp") cp = '&';
        else if (ent == "lt") cp = '<';
        else if (ent == "gt") cp = '>';
        else if (ent == "quot") cp = '"';
        else if (ent == "apos") cp = '\'';
        else if (ent == "nbsp") cp = ' ';
        else if (ent[0] == '#') {
          cp = (ent[1] == 'x' || ent[1] == 'X') ? strtoul(ent.c_str() + 2, nullptr, 16)
                                                 : strtoul(ent.c_str() + 1, nullptr, 10);
        }
        if (cp != 0) {
          appendUtf8(out, cp);
          i = semi;
          continue;
        }
      }
    }
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    if (c == ' ' && (out.length() == 0 || out[out.length() - 1] == ' ')) continue;
    out += c;
  }
  while (out.length() > 0 && out[out.length() - 1] == ' ') out.remove(out.length() - 1);
  return out;
}

// Testo di <title> dentro `item` (gestisce CDATA); vuoto se manca.
static String itemTitle(const String& item) {
  int a = item.indexOf("<title>");
  if (a < 0) return "";
  a += 7;
  int b = item.indexOf("</title>", a);
  if (b < 0) return "";
  String t = item.substring(a, b);
  t.trim();
  if (t.startsWith("<![CDATA[")) {
    t = t.substring(9);
    int e = t.lastIndexOf("]]>");
    if (e >= 0) t = t.substring(0, e);
  }
  t = decodeText(t);
  while (t.length() > MAX_TITLE_BYTES) {  // taglio sul bordo di un carattere UTF-8
    size_t cut = MAX_TITLE_BYTES;
    while (cut > 0 && ((uint8_t)t[cut] & 0xC0) == 0x80) cut--;
    t = t.substring(0, cut);
  }
  return t;
}

// Legge il feed in streaming (senza tenerlo tutto in memoria) fermandosi dopo i primi titoli.
static int readItems(HTTPClient& http, String* out) {
  WiFiClient* stream = http.getStreamPtr();
  String buf;
  buf.reserve(4096);
  int n = 0;
  size_t total = 0;
  uint32_t t0 = millis();
  uint8_t chunk[512];
  while (n < NEWS_MAX_ITEMS && total < MAX_FEED_BYTES && millis() - t0 < 20000 &&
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

    int e;
    while (n < NEWS_MAX_ITEMS && (e = buf.indexOf("</item>")) >= 0) {
      int s = buf.lastIndexOf("<item", e);  // il resto e' l'intestazione del canale
      if (s >= 0) {
        String t = itemTitle(buf.substring(s, e));
        if (t.length() > 0) out[n++] = t;
      }
      buf.remove(0, e + 7);
    }
    if (buf.length() > 8192) buf.remove(0, buf.length() - 4096);
  }
  return n;
}

bool newsRefresh() {
  bool ok = false;
  if (wifiConnect()) {
    // Dati pubblici e non sensibili: niente verifica del certificato (come per Fortune).
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(15000);
    http.setUserAgent("PaperDesk/1.0");
    http.useHTTP10(true);  // niente risposta "chunked": si legge il flusso cosi' com'e'
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (http.begin(client, NEWS_URL)) {
      if (http.GET() == HTTP_CODE_OK) {
        String items[NEWS_MAX_ITEMS];
        int n = readItems(http, items);
        if (n > 0) {
          String all;
          for (int i = 0; i < n; i++) {
            if (i > 0) all += '\n';
            all += items[i];
            titles[i] = items[i];
          }
          rtc_time_t t;
          M5.RTC.getTime(&t);
          count = n;
          updatedMin = t.hour * 60 + t.min;
          prefs.putString("news", all);
          prefs.putInt("newsT", updatedMin);
          ok = true;
        }
      }
      http.end();
    }
  }
  wifiOff();
  minutesToNews = ok ? NEWS_REFRESH_MIN : 15;
  return ok;
}
