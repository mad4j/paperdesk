#include "timekeeping.h"
#include "config.h"
#include "net.h"
#include "power.h"
#include "ui.h"

// Lo stato che deve sopravvivere al deep sleep sta in memoria RTC; i minuti alla
// prossima sincronizzazione sono contati con l'RTC perche' millis() ripartirebbe da zero.
RTC_DATA_ATTR bool lastSyncOk = true;
RTC_DATA_ATTR int32_t minutesToSync = 0;
RTC_DATA_ATTR int32_t lastSyncDeltaSec = 0;
RTC_DATA_ATTR bool haveSyncDelta = false;

void timekeepingInit() {
  setenv("TZ", TZ_INFO, 1);
  tzset();
}

void setRtcFromTm(const struct tm& ti) {
  rtc_time_t rt;
  rt.hour = ti.tm_hour;
  rt.min = ti.tm_min;
  rt.sec = ti.tm_sec;
  M5.RTC.setTime(&rt);

  rtc_date_t rd;
  rd.year = ti.tm_year + 1900;
  rd.mon = ti.tm_mon + 1;
  rd.day = ti.tm_mday;
  rd.week = ti.tm_wday;
  M5.RTC.setDate(&rd);
}

void setRtcFromCompileTime() {
  static const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0};
  int day = 1, year = 2026, hh = 0, mm = 0, ss = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
  sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  const char* p = strstr(months, mon);
  int m = p ? (int)(p - months) / 3 : 0;

  struct tm ti = {};
  ti.tm_year = year - 1900;
  ti.tm_mon = m;
  ti.tm_mday = day;
  ti.tm_hour = hh;
  ti.tm_min = mm;
  ti.tm_sec = ss;
  mktime(&ti);  // normalizza e calcola tm_wday
  setRtcFromTm(ti);
}

bool syncTimeNtp() {
  if (wifiSsid.length() == 0) return false;

  bool ok = false;
  if (wifiConnect()) {
#if SHOW_SYNC_PROGRESS
    renderHeader();  // mostra l'icona Wi-Fi attiva
#endif
    // l'orario di sistema sopravvive al deep sleep (e deriva): azzerarlo evita che
    // getLocalTime() torni subito con un'ora non ancora sincronizzata
    struct timeval zero = {0, 0};
    settimeofday(&zero, nullptr);
    configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
    struct tm ti;
    if (getLocalTime(&ti, 10000)) {
      if (rtcPlausible()) {
        struct tm n = ti;
        n.tm_isdst = -1;
        lastSyncDeltaSec = rtcSeconds() - (int32_t)mktime(&n);
        haveSyncDelta = true;
      }
      setRtcFromTm(ti);
      ok = true;
    }
  }
  wifiOff();
  return ok;
}

bool rtcPlausible() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  return d.year >= 2025;
}

bool ensureTime() {
  bool synced = syncTimeNtp();
  if (!synced && !rtcPlausible()) setRtcFromCompileTime();
  return synced;
}

void scheduleSync(bool ok) {
  lastSyncOk = ok;
  minutesToSync = ok ? CLOCK_SYNC_HOURS * 60 : 60;
}

bool syncDue() {
  return wifiSsid.length() > 0 && !lowBattery && minutesToSync <= 0;
}

int32_t rtcSeconds() {
  rtc_date_t d;
  rtc_time_t t;
  M5.RTC.getDate(&d);
  M5.RTC.getTime(&t);
  struct tm ti = {};
  ti.tm_year = d.year - 1900;
  ti.tm_mon = d.mon - 1;
  ti.tm_mday = d.day;
  ti.tm_hour = t.hour;
  ti.tm_min = t.min;
  ti.tm_sec = t.sec;
  ti.tm_isdst = -1;
  return (int32_t)mktime(&ti);  // l'RTC e' in ora locale: mktime la converte in UTC
}

int32_t utcDayNumber() {
  return rtcSeconds() / 86400;
}
