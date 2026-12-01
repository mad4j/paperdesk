// Pagina "Stato": la barra in alto e, sotto, lo stato del dispositivo (batteria, WiFi,
// prossimi aggiornamenti dei dati, memoria, schermo).

#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "fortune.h"
#include "net.h"
#include "news.h"
#include "photo.h"
#include "power.h"
#include "timekeeping.h"
#include "ui.h"
#include "weather.h"

// "ora", "tra 40 min", "tra 5 h", "tra 2 g"
static String untilText(int32_t minutes) {
  if (minutes <= 0) return "ora";
  if (minutes < 60) return "tra " + String(minutes) + " min";
  if (minutes < 48 * 60) return "tra " + String((minutes + 30) / 60) + " h";
  return "tra " + String(minutes / (24 * 60)) + " g";
}

// Dominio di un indirizzo, senza schema, percorso e "www."
static String hostOf(const char* url) {
  String s = url;
  int p = s.indexOf("://");
  if (p >= 0) s = s.substring(p + 3);
  int slash = s.indexOf('/');
  if (slash >= 0) s = s.substring(0, slash);
  if (s.startsWith("www.")) s = s.substring(4);
  return s;
}

static String ellipsize(const String& s, int maxChars) {
  if ((int)s.length() <= maxChars) return s;
  String out = s.substring(0, maxChars - 3);
  while (out.length() > 0 && ((uint8_t)out[out.length() - 1] & 0xC0) == 0x80) {
    out.remove(out.length() - 1);  // non lasciare a meta' un carattere UTF-8
  }
  return out + "...";
}

static String memoryText() {
  char buf[32];
  snprintf(buf, sizeof(buf), "%u KB / %.1f MB", (unsigned)(ESP.getFreeHeap() / 1024),
           ESP.getFreePsram() / 1048576.0);
  return buf;
}

static String sleepText() {
#if DEEP_SLEEP
  return "Deep sleep";
#elif LIGHT_SLEEP
  return "Light sleep";
#else
  return "Disattivato";
#endif
}

static String screenText() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  return "ogni " + String(refreshEveryMin(t)) + " min";
}

static String batteryText() {
  char buf[32];
  snprintf(buf, sizeof(buf), "%d%% - %.2f V", batteryPct(), batteryMillivolts() / 1000.0);
  return buf;
}

static String powerText() {
  if (charging) return "In carica";
  return lowBattery ? "Risparmio (batteria)" : "A batteria";
}

static String clockText() {
  if (wifiSsid.length() == 0) return "Senza WiFi";
  String s = lastSyncOk ? "ok" : "errore";
  if (haveSyncDelta) s += String(", delta ") + (lastSyncDeltaSec > 0 ? "+" : "") + lastSyncDeltaSec + " s";
  return s + ", " + untilText(minutesToSync);
}

static String weatherText() {
  if (wifiSsid.length() == 0) return "Senza WiFi";
  return String(weatherCode >= 0 ? "ok, " : "nessun dato, ") + untilText(minutesToWeather);
}

static String newsText() {
  if (wifiSsid.length() == 0) return "Senza WiFi";
  return String(newsCount()) + " titoli, " + untilText(minutesToNews);
}

static String quoteText() {
  if (fortuneDay == 0) return "Nessuna";
  return fortuneDay == utcDayNumber() ? "Di oggi" : "Non aggiornata";
}

static String photoText() {
  if (!photoAvailable()) return wifiSsid.length() == 0 ? "Senza WiFi" : "Nessuna";
  return photoIsToday() ? "Di oggi" : "Di un altro giorno";
}

void drawStatusCard(int px, int py, int pw, int ph) {
  drawPanel(px, py, pw, ph);
  drawText("Stato del dispositivo", px + 22, py + 14, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);
  drawText("Build " __DATE__, px + pw - 22, py + 20, TR_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  canvas.drawFastHLine(px + 20, py + 56, pw - 40, C_GRID);

  const String wifiName = wifiSsid.length() > 0 ? ellipsize(wifiSsid, 20) : String("Non configurato");
  const String rssi = wifiLastRssi != 0 ? String(wifiLastRssi) + " dBm (ultimo)" : String("n.d.");

  struct Row {
    const char* label;
    String value;
  };
  const Row left[] = {
      {"Batteria", batteryText()}, {"Alimentazione", powerText()},
      {"WiFi", wifiName},          {"Segnale", rssi},
      {"Memoria libera", memoryText()}, {"Sonno", sleepText()},
  };
  const Row right[] = {
      {"Orologio", clockText()}, {"Meteo", weatherText()},   {"Notizie", newsText()},
      {"Citazione", quoteText()}, {"Foto", photoText()},     {"Schermo", screenText()},
  };

  const int rows = sizeof(left) / sizeof(left[0]);
  const int top = py + 64, rowH = 38;  // sotto restano le righe delle fonti
  const int colW = pw / 2;
  const int labelW = 160;
  canvas.drawFastVLine(px + colW, top + 4, rowH * rows - 8, C_GRID);

  for (int c = 0; c < 2; c++) {
    const Row* col = c == 0 ? left : right;
    const int x = px + c * colW + 22;
    for (int i = 0; i < rows; i++) {
      const int y = top + i * rowH + rowH / 2;
      drawText(col[i].label, x, y, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
      drawText(col[i].value.c_str(), x + labelW, y, ML_DATUM, FS_LABEL, C_TEXT, C_PANEL);
      if (i < rows - 1) canvas.drawFastHLine(x - 6, y + rowH / 2, colW - 40, C_GRID);
    }
  }

  // da dove arrivano le informazioni
  const String ntp = "pool.ntp.org, time.google.com";
  const String weather = "open-meteo.com, ipwho.is";
  const String news = hostOf(NEWS_URL);
  const String quote = hostOf(FORTUNE_URL);
  const String photo = hostOf(PHOTO_URL);
  const String word = hostOf(WORD_URL);
  const Row sources[2][3] = {
      {{"Ora", ntp}, {"Meteo", weather}, {"Notizie", news}},
      {{"Citazione", quote}, {"Foto", photo}, {"Parola", word}},
  };
  const int srcTop = top + rows * rowH + 6, srcH = 26;
  canvas.drawFastHLine(px + 20, srcTop - 3, pw - 40, C_GRID);
  for (int c = 0; c < 2; c++) {
    const int x = px + c * colW + 22;
    for (int i = 0; i < 3; i++) {
      if (sources[c][i].value.length() == 0) continue;
      const int y = srcTop + i * srcH + srcH / 2 + 2;
      const String label = String(sources[c][i].label) + ": ";
      const int w = drawText(label.c_str(), x, y, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
      drawText(sources[c][i].value.c_str(), x + w, y, ML_DATUM, FS_SMALL, C_TEXT, C_PANEL);
    }
  }
}

void drawStatusPanel() {
  drawHeader();
  drawStatusCard(15, 132, 930, 393);
}
