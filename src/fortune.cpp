#include "fortune.h"
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <math.h>
#include "config.h"
#include "net.h"
#include "power.h"
#include "storage.h"
#include "timekeeping.h"

RTC_DATA_ATTR int32_t fortuneDay = 0;
RTC_DATA_ATTR int32_t minutesToFortune = 0;

// Copia locale del database in flash (LittleFS) e stato della sua validita': esiste, e
// quando e' stata verificata l'ultima volta con il sito (giorno UTC).
static const char* CACHE_FILE = "/quotes.json";
static const size_t MAX_CACHE_SIZE = 256 * 1024;
static RTC_DATA_ATTR bool haveCache = false;
static RTC_DATA_ATTR int32_t cacheCheckedDay = 0;

void fortuneInit() {
  fortuneDay = prefs.getInt("qday", 0);
  haveCache = prefs.getBool("qhave", false);
  cacheCheckedDay = prefs.getInt("qchk", 0);
}

bool fortuneLoad(Quote& q) {
  q.text = prefs.getString("qtext", "");
  q.author = prefs.getString("qauth", "");
  return q.text.length() > 0;
}

bool fortuneDue() {
  return !lowBattery && minutesToFortune <= 0 && (wifiSsid.length() > 0 || haveCache) &&
         rtcPlausible() && fortuneDay != utcDayNumber();
}

bool fortuneNeedsNetwork() {
  if (wifiSsid.length() == 0) return false;
  int32_t age = utcDayNumber() - cacheCheckedDay;
  return !haveCache || age >= FORTUNE_REVALIDATE_DAYS || age < 0;
}

// ---------------------------------------------------------------------
//  Scarica il corpo della risposta in PSRAM (il database e' di ~35 KB)
// ---------------------------------------------------------------------

class PsramSink : public Stream {
 public:
  ~PsramSink() { heap_caps_free(buf); }

  char* buf = nullptr;
  size_t len = 0;
  bool overflow = false;

  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* data, size_t n) override {
    if (len + n + 1 > cap) {
      size_t newCap = max(cap * 2, len + n + 1 + 4096);
      char* nb = newCap > MAX_SIZE
                     ? nullptr
                     : (char*)heap_caps_realloc(buf, newCap, MALLOC_CAP_SPIRAM);
      if (!nb) {
        overflow = true;
        return 0;
      }
      buf = nb;
      cap = newCap;
    }
    memcpy(buf + len, data, n);
    len += n;
    buf[len] = 0;
    return n;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }

 private:
  static constexpr size_t MAX_SIZE = 256 * 1024;
  size_t cap = 0;
};

// ---------------------------------------------------------------------
//  Lettura minimale del JSON: array di oggetti {"text": ..., "author": ...}
// ---------------------------------------------------------------------

static void appendUtf8(String& out, uint32_t cp) {
  if (cp < 0x80) {
    out += (char)cp;
  } else if (cp < 0x800) {
    out += (char)(0xC0 | (cp >> 6));
    out += (char)(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += (char)(0xE0 | (cp >> 12));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  } else {
    out += (char)(0xF0 | (cp >> 18));
    out += (char)(0x80 | ((cp >> 12) & 0x3F));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  }
}

static bool parseHex4(const char* p, const char* end, uint32_t& v) {
  if (end - p < 4) return false;
  v = 0;
  for (int i = 0; i < 4; i++) {
    char c = p[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= c - '0';
    else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
    else return false;
  }
  return true;
}

// `p` punta al '"' iniziale; al ritorno punta dopo il '"' finale.
static bool parseString(const char*& p, const char* end, String& out) {
  out = "";
  if (p >= end || *p != '"') return false;
  ++p;
  while (p < end && *p != '"') {
    if (*p != '\\') {
      out += *p++;
      continue;
    }
    if (++p >= end) return false;
    char c = *p++;
    switch (c) {
      case 'n': out += '\n'; break;
      case 't': out += '\t'; break;
      case 'r': break;
      case 'b': case 'f': break;
      case 'u': {
        uint32_t cp;
        if (!parseHex4(p, end, cp)) return false;
        p += 4;
        uint32_t lo;
        if (cp >= 0xD800 && cp < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u' &&
            parseHex4(p + 2, end, lo) && lo >= 0xDC00 && lo < 0xE000) {
          cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          p += 6;
        }
        appendUtf8(out, cp);
        break;
      }
      default: out += c;  // \" \\ \/
    }
  }
  if (p >= end) return false;
  ++p;
  return true;
}

// Conta gli oggetti dell'array radice; se `k` >= 0 salva in *obj il puntatore al k-esimo.
static int scanObjects(const char* p, const char* end, int k, const char** obj) {
  int depth = 0, n = 0;
  bool inStr = false;
  for (; p < end; ++p) {
    char c = *p;
    if (inStr) {
      if (c == '\\') ++p;
      else if (c == '"') inStr = false;
      continue;
    }
    if (c == '"') {
      inStr = true;
    } else if (c == '{' || c == '[') {
      if (c == '{' && depth == 1) {
        if (n == k && obj) *obj = p;
        n++;
      }
      depth++;
    } else if (c == '}' || c == ']') {
      depth--;
    }
  }
  return n;
}

// `p` punta al '{' dell'oggetto.
static bool parseQuoteObject(const char* p, const char* end, Quote& q) {
  bool gotText = false;
  ++p;
  while (p < end) {
    while (p < end && (isspace((unsigned char)*p) || *p == ',')) ++p;
    if (p >= end || *p == '}') break;
    String key;
    if (!parseString(p, end, key)) return false;
    while (p < end && (isspace((unsigned char)*p) || *p == ':')) ++p;
    if (p < end && *p == '"') {
      String value;
      if (!parseString(p, end, value)) return false;
      if (key == "text") {
        q.text = value;
        gotText = true;
      } else if (key == "author") {
        q.author = value;
      }
    } else {
      while (p < end && *p != ',' && *p != '}') ++p;  // valore non testuale: si ignora
    }
  }
  return gotText;
}

// ---------------------------------------------------------------------
//  Stessa scelta del sito: l'elenco viene rimescolato con un generatore
//  pseudo-casuale con seed = giorno, poi si prende l'elemento (giorno * 13) % n.
// ---------------------------------------------------------------------

static int pickQuoteIndex(int n, uint32_t day) {
  int* perm = new int[n];
  for (int i = 0; i < n; i++) perm[i] = i;
  uint64_t state = day;
  for (int i = n - 1; i > 0; i--) {
    state = (state * 1664525ULL + 1013904223ULL) % 4294967296ULL;
    int j = (int)floor((state / 4294967296.0) * (i + 1));
    int tmp = perm[i];
    perm[i] = perm[j];
    perm[j] = tmp;
  }
  int picked = perm[(int)(((uint64_t)day * 13) % n)];
  delete[] perm;
  return picked;
}

static bool storeQuote(const char* json, size_t len, int32_t day) {
  const char* end = json + len;
  int n = scanObjects(json, end, -1, nullptr);
  if (n <= 0) return false;

  const char* obj = nullptr;
  scanObjects(json, end, pickQuoteIndex(n, (uint32_t)day), &obj);
  Quote q;
  if (!obj || !parseQuoteObject(obj, end, q)) return false;
  if (q.author.length() == 0) q.author = "Anonimo";

  prefs.putString("qtext", q.text);
  prefs.putString("qauth", q.author);
  prefs.putInt("qday", day);
  fortuneDay = day;
  return true;
}

static bool writeCache(const char* data, size_t len) {
  if (!LittleFS.begin(true)) return false;
  File f = LittleFS.open(CACHE_FILE, "w");
  bool ok = f && f.write((const uint8_t*)data, len) == len;
  if (f) f.close();
  if (!ok) LittleFS.remove(CACHE_FILE);
  LittleFS.end();
  return ok;
}

// Sceglie la citazione di `day` dalla copia locale e la salva. Se la copia manca o e'
// rovinata la dimentica, cosi' verra' riscaricata.
static bool pickFromCache(int32_t day) {
  bool ok = false;
  if (LittleFS.begin(true)) {
    File f = LittleFS.open(CACHE_FILE, "r");
    if (f) {
      size_t n = f.size();
      char* buf = n > 0 && n <= MAX_CACHE_SIZE
                      ? (char*)heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM)
                      : nullptr;
      if (buf) {
        if (f.read((uint8_t*)buf, n) == n) {
          buf[n] = 0;
          ok = storeQuote(buf, n, day);
        }
        heap_caps_free(buf);
      }
      f.close();
    }
    LittleFS.end();
  }
  if (!ok) {
    haveCache = false;
    prefs.putBool("qhave", false);
  }
  return ok;
}

static void markChecked(int32_t day) {
  cacheCheckedDay = day;
  prefs.putInt("qchk", day);
}

// Scarica il database solo se il sito e' cambiato (richiesta condizionata con ETag) e
// aggiorna la copia locale. Se non riesce resta quella che c'e'.
static void updateCache(int32_t day) {
  if (wifiConnect()) {
    // Contenuto pubblico e non sensibile: non si verifica il certificato per non
    // dover incorporare (e aggiornare) i certificati radice nel firmware.
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(15000);
    if (http.begin(client, FORTUNE_URL)) {
      const char* keys[] = {"ETag"};
      http.collectHeaders(keys, 1);
      String oldEtag = haveCache ? prefs.getString("qetag", "") : "";
      if (oldEtag.length() > 0) http.addHeader("If-None-Match", oldEtag);

      int code = http.GET();
      if (code == HTTP_CODE_NOT_MODIFIED) {
        markChecked(day);
      } else if (code == HTTP_CODE_OK) {
        String etag = http.header("ETag");
        PsramSink sink;
        int got = http.writeToStream(&sink);
        if (got > 0 && !sink.overflow && sink.buf &&
            scanObjects(sink.buf, sink.buf + sink.len, -1, nullptr) > 0 &&
            writeCache(sink.buf, sink.len)) {
          prefs.putString("qetag", etag);
          prefs.putBool("qhave", true);
          haveCache = true;
          markChecked(day);
        }
      }
      http.end();
    }
  }
  wifiOff();
}

// La citazione del giorno si sceglie dalla copia locale: la rete serve solo per averla la
// prima volta e per rivalidarla ogni FORTUNE_REVALIDATE_DAYS giorni.
bool fortuneRefresh() {
  int32_t day = utcDayNumber();
  if (fortuneNeedsNetwork()) updateCache(day);
  bool ok = haveCache && pickFromCache(day);
  minutesToFortune = ok ? 0 : 60;
  return ok;
}
