// Parola del giorno da https://unaparolaalgiorno.it/. La pagina e' generata dal server:
// dopo l'intestazione "La parola del giorno" ci sono la data, la parola (un link a
// /significato/...), il significato, l'etimologia e un esempio tra virgolette. Si legge il
// flusso HTTP e ci si ferma appena la sezione e' completa (circa 35 KB su 105), senza
// usare le classi CSS, che cambiano a ogni versione del sito.

#include "word.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <M5EPD.h>
#include "config.h"
#include "net.h"
#include "news.h"
#include "power.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"

RTC_DATA_ATTR int32_t minutesToWord = 0;

static const size_t MAX_SCAN_BYTES = 150000;    // la sezione sta nei primi ~35 KB
static const size_t MAX_SECTION_BYTES = 6000;
static const size_t MAX_WORD_BYTES = 40;
static const size_t MAX_MEANING_BYTES = 320;
static const size_t MAX_EXAMPLE_BYTES = 220;

static String curWord, curMeaning, curExample;
static int32_t wordDay = 0;  // giorno (aaaammgg) della parola salvata
static bool loaded = false;

static int32_t today() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  return d.year * 10000 + d.mon * 100 + d.day;
}

// La RAM non sopravvive al deep sleep: la parola si rilegge dalla NVS quando serve.
static void ensureLoaded() {
  if (loaded) return;
  loaded = true;
  curWord = prefs.getString("wWord", "");
  curMeaning = prefs.getString("wMean", "");
  curExample = prefs.getString("wEx", "");
  wordDay = prefs.getInt("wDay", 0);
}

bool wordAvailable() {
  ensureLoaded();
  return curWord.length() > 0 && curMeaning.length() > 0;
}

const String& wordText() {
  ensureLoaded();
  return curWord;
}

const String& wordMeaning() {
  ensureLoaded();
  return curMeaning;
}

const String& wordExample() {
  ensureLoaded();
  return curExample;
}

bool wordDue() {
  // come le notizie, sulle pagine a tutto schermo diverse da Notizie il WiFi non si accende
  if (currentPage == PAGE_ART || currentPage == PAGE_CALENDAR || currentPage == PAGE_PHOTO) {
    return false;
  }
  if (wifiSsid.length() == 0 || lowBattery || !rtcPlausible() || minutesToWord > 0) {
    return false;
  }
  ensureLoaded();
  return wordDay != today();
}

// Testo di `html` senza i tag, con le entita' sostituite.
static String stripTags(const String& html) {
  String t;
  t.reserve(html.length());
  bool inTag = false;
  for (size_t i = 0; i < html.length(); i++) {
    char c = html[i];
    if (c == '<') inTag = true;
    else if (c == '>') inTag = false;
    else if (!inTag) t += c;
  }
  return decodeText(t);
}

// Taglio sul bordo di un carattere UTF-8.
static void limitBytes(String& s, size_t maxBytes) {
  if (s.length() <= maxBytes) return;
  size_t cut = maxBytes;
  while (cut > 0 && ((uint8_t)s[cut] & 0xC0) == 0x80) cut--;
  s = s.substring(0, cut);
}

// Legge il flusso fino alla fine della sezione della parola del giorno.
static bool readSection(HTTPClient& http, String& section) {
  static const char* START = "La parola del giorno";
  static const char* END = "Leggi tutta la parola";
  WiFiClient* stream = http.getStreamPtr();
  String buf;
  buf.reserve(4096);
  bool started = false;
  size_t total = 0;
  uint32_t t0 = millis();
  uint8_t chunk[512];
  while (total < MAX_SCAN_BYTES && millis() - t0 < 20000 &&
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

    if (!started) {
      int s = buf.indexOf(START);
      if (s >= 0) {
        buf.remove(0, s);
        started = true;
      } else if (buf.length() > 64) {
        buf.remove(0, buf.length() - 64);  // il marcatore potrebbe essere a cavallo di due letture
      }
    }
    if (started && (buf.indexOf(END) >= 0 || buf.length() > MAX_SECTION_BYTES)) {
      section = buf;
      return true;
    }
  }
  return false;
}

static const char* MONTHS[] = {"gennaio", "febbraio", "marzo",     "aprile",  "maggio",  "giugno",
                               "luglio",  "agosto",   "settembre", "ottobre", "novembre", "dicembre"};

// -1 = data non riconosciuta, 0 = non e' oggi, 1 = e' oggi.
static int dateIsToday(String dateText) {
  dateText.trim();
  dateText.toLowerCase();
  int day = dateText.toInt();
  int sp = dateText.indexOf(' ');
  if (day < 1 || day > 31 || sp < 0) return -1;
  String month = dateText.substring(sp + 1);
  month.trim();
  for (int m = 0; m < 12; m++) {
    if (month == MONTHS[m]) {
      rtc_date_t d;
      M5.RTC.getDate(&d);
      return d.mon == m + 1 && d.day == day ? 1 : 0;
    }
  }
  return -1;
}

enum ParseResult { PARSE_OK, PARSE_FAILED, PARSE_STALE };

static ParseResult parseSection(const String& s, String& w, String& m, String& e) {
  // la data accanto all'intestazione: se non e' oggi il sito non ha ancora cambiato parola
  int h1 = s.indexOf("</h1>");
  if (h1 >= 0) {
    int a = s.indexOf("<span", h1);
    int b = a >= 0 && a - h1 < 12 ? s.indexOf('>', a) : -1;
    int c = b >= 0 ? s.indexOf("</span>", b) : -1;
    if (c >= 0 && dateIsToday(stripTags(s.substring(b + 1, c))) == 0) return PARSE_STALE;
  }

  int link = s.indexOf("href=\"/significato/");
  int gt = link >= 0 ? s.indexOf('>', link) : -1;
  int end = gt >= 0 ? s.indexOf("</a>", gt) : -1;
  if (end < 0) return PARSE_FAILED;
  w = stripTags(s.substring(gt + 1, end));
  if (w.length() == 0 || w.length() > MAX_WORD_BYTES) return PARSE_FAILED;

  // paragrafi seguenti: significato, etimologia (non usata) ed esempio, che inizia con «
  m = "";
  e = "";
  int pos = end;
  while (true) {
    int p = s.indexOf("<p", pos);
    if (p < 0) break;
    char next = s[p + 2];
    int open = s.indexOf('>', p);
    int close = open >= 0 ? s.indexOf("</p>", open) : -1;
    if (close < 0) break;
    pos = close + 4;
    if (next != ' ' && next != '>') continue;
    String text = stripTags(s.substring(open + 1, close));
    if (text.length() == 0) continue;
    if (m.length() == 0) m = text;
    else if (e.length() == 0 && text.startsWith("\xC2\xAB")) e = text;
  }
  if (m.length() == 0) return PARSE_FAILED;
  limitBytes(m, MAX_MEANING_BYTES);
  limitBytes(e, MAX_EXAMPLE_BYTES);
  return PARSE_OK;
}

bool wordRefresh() {
  ensureLoaded();
  bool changed = false;
  int32_t retryMin = 60;
  if (wifiConnect()) {
    // Dati pubblici e non sensibili: niente verifica del certificato (come per le notizie).
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(15000);
    http.setUserAgent("PaperDesk/1.0");
    http.useHTTP10(true);  // niente risposta "chunked": si legge il flusso cosi' com'e'
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (http.begin(client, WORD_URL)) {
      if (http.GET() == HTTP_CODE_OK) {
        String section;
        if (readSection(http, section)) {
          String w, m, e;
          ParseResult r = parseSection(section, w, m, e);
          if (r == PARSE_OK) {
            changed = w != curWord || m != curMeaning || e != curExample;
            curWord = w;
            curMeaning = m;
            curExample = e;
            wordDay = today();
            prefs.putString("wWord", curWord);
            prefs.putString("wMean", curMeaning);
            prefs.putString("wEx", curExample);
            prefs.putInt("wDay", wordDay);
            retryMin = 0;
          } else if (r == PARSE_STALE) {
            retryMin = 30;
          }
        }
      }
      http.end();
    }
  }
  wifiOff();
  minutesToWord = retryMin;
  return changed;
}
