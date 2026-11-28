#include "weather.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <M5EPD.h>
#include "config.h"
#include "net.h"
#include "power.h"
#include "storage.h"
#include "timekeeping.h"

RTC_DATA_ATTR int weatherCode = -1;
RTC_DATA_ATTR int weatherTempMax = WEATHER_TEMP_UNKNOWN;
RTC_DATA_ATTR int weatherTempMin = WEATHER_TEMP_UNKNOWN;
RTC_DATA_ATTR int weatherRainPct = -1;
RTC_DATA_ATTR int32_t minutesToWeather = 0;

// Posizione usata per la previsione: ricavata dall'indirizzo IP e salvata in NVS.
// Finche' non e' disponibile si usano le coordinate di config.h.
static RTC_DATA_ATTR float geoLat = WEATHER_LAT;
static RTC_DATA_ATTR float geoLon = WEATHER_LON;
static RTC_DATA_ATTR bool geoPending = false;

void weatherInit() {
  weatherCode = prefs.getInt("wcode", -1);
  weatherTempMax = prefs.getInt("wtmax", WEATHER_TEMP_UNKNOWN);
  weatherTempMin = prefs.getInt("wtmin", WEATHER_TEMP_UNKNOWN);
  weatherRainPct = prefs.getInt("wrain", -1);
  geoLat = prefs.getFloat("glat", WEATHER_LAT);
  geoLon = prefs.getFloat("glon", WEATHER_LON);
}

void weatherLocationChanged() {
  geoPending = true;
  minutesToWeather = 0;
}

bool weatherDue() {
  return wifiSsid.length() > 0 && !lowBattery && rtcPlausible() && minutesToWeather <= 0;
}

// Cerca "weather_code":[N] nella sezione "daily" della risposta.
static bool parseCode(const String& body, int& code) {
  int d = body.indexOf("\"daily\"");
  if (d < 0) return false;
  int k = body.indexOf("\"weather_code\":[", d);
  if (k < 0) return false;
  const char* p = body.c_str() + k + strlen("\"weather_code\":[");
  if (*p < '0' || *p > '9') return false;
  code = atoi(p);
  return true;
}

// Legge il numero che segue `key` (es. "\"latitude\":"), tollerando spazi.
static bool parseNumber(const String& body, const char* key, float& out) {
  int k = body.indexOf(key);
  if (k < 0) return false;
  const char* p = body.c_str() + k + strlen(key);
  while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
  if (*p != '-' && (*p < '0' || *p > '9')) return false;
  out = atof(p);
  return true;
}

// Geolocalizzazione dall'indirizzo IP pubblico (ipwho.is, gratuito e senza chiave).
static bool locateByIp(WiFiClientSecure& client) {
  HTTPClient http;
  http.setTimeout(10000);
  bool ok = false;
  if (http.begin(client, "https://ipwho.is/?fields=success,latitude,longitude")) {
    if (http.GET() == HTTP_CODE_OK) {
      String body = http.getString();
      float lat, lon;
      if (body.indexOf("\"success\": true") >= 0 || body.indexOf("\"success\":true") >= 0) {
        if (parseNumber(body, "\"latitude\":", lat) && parseNumber(body, "\"longitude\":", lon)) {
          geoLat = lat;
          geoLon = lon;
          prefs.putFloat("glat", lat);
          prefs.putFloat("glon", lon);
          ok = true;
        }
      }
    }
    http.end();
  }
  return ok;
}

bool weatherRefresh() {
  bool ok = false;
  if (wifiConnect()) {
    // Dati pubblici e non sensibili: niente verifica del certificato (come per Fortune).
    WiFiClientSecure client;
    client.setInsecure();

    if (geoPending && locateByIp(client)) geoPending = false;

    char url[280];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
             "precipitation_probability_max&timezone=auto&forecast_days=1",
             (double)geoLat, (double)geoLon);
    HTTPClient http;
    http.setTimeout(15000);
    if (http.begin(client, url)) {
      int code;
      if (http.GET() == HTTP_CODE_OK) {
        String body = http.getString();
        if (parseCode(body, code)) {
          weatherCode = code;
          prefs.putInt("wcode", code);
          // gli altri valori sono facoltativi (la probabilita' puo' essere null)
          float v;
          weatherTempMax = parseNumber(body, "\"temperature_2m_max\":[", v)
                               ? (int)lroundf(v) : WEATHER_TEMP_UNKNOWN;
          weatherTempMin = parseNumber(body, "\"temperature_2m_min\":[", v)
                               ? (int)lroundf(v) : WEATHER_TEMP_UNKNOWN;
          weatherRainPct = parseNumber(body, "\"precipitation_probability_max\":[", v)
                               ? constrain((int)lroundf(v), 0, 100) : -1;
          prefs.putInt("wtmax", weatherTempMax);
          prefs.putInt("wtmin", weatherTempMin);
          prefs.putInt("wrain", weatherRainPct);
          ok = true;
        }
      }
      http.end();
    }
  }
  wifiOff();

  if (ok) {
    // aggiorna a intervalli regolari e di nuovo poco dopo mezzanotte
    rtc_time_t t;
    M5.RTC.getTime(&t);
    int32_t toMidnight = 1440 - ((int32_t)t.hour * 60 + t.min) + 2;
    minutesToWeather = min<int32_t>(WEATHER_REFRESH_HOURS * 60, toMidnight);
  } else {
    minutesToWeather = 60;
  }
  return ok;
}
