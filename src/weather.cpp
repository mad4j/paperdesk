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
RTC_DATA_ATTR int32_t minutesToWeather = 0;

void weatherInit() {
  weatherCode = prefs.getInt("wcode", -1);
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

bool weatherRefresh() {
  bool ok = false;
  if (wifiConnect()) {
    char url[200];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&daily=weather_code&timezone=auto&forecast_days=1",
             (double)WEATHER_LAT, (double)WEATHER_LON);
    // Dati pubblici e non sensibili: niente verifica del certificato (come per Fortune).
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(15000);
    if (http.begin(client, url)) {
      int code;
      if (http.GET() == HTTP_CODE_OK && parseCode(http.getString(), code)) {
        weatherCode = code;
        prefs.putInt("wcode", code);
        ok = true;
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
