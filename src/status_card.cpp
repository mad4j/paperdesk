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

// Batteria con livello di carica centrata verticalmente in `cy`: in carica il riempimento e'
// chiaro e c'e' un fulmine, altrimenti il riempimento e' scuro (si va a batteria).
static void drawPowerIcon(int x, int cy) {
  const int bw = 34, bh = 18, by = cy - bh / 2;
  canvas.drawRoundRect(x, by, bw, bh, 4, C_TEXT);
  canvas.drawRoundRect(x + 1, by + 1, bw - 2, bh - 2, 3, C_TEXT);
  canvas.fillRoundRect(x + bw, by + 5, 3, bh - 10, 1, C_TEXT);
  const int pct = batteryPct();
  const int fw = max(pct > 0 ? 2 : 0, (bw - 6) * pct / 100);
  if (fw > 0) canvas.fillRoundRect(x + 3, by + 3, fw, bh - 6, 2, charging ? C_BAR_PREV : C_BAR_TODAY);
  if (charging) {
    const int bx = x + (bw - 9) / 2, ty = by + 2, h = 14;
    auto sx = [&](int v) { return bx + v * h / 30; };
    auto sy = [&](int v) { return ty + v * h / 30; };
    canvas.fillTriangle(sx(11), sy(0), sx(1), sy(17), sx(9), sy(17), C_TEXT);
    canvas.fillTriangle(sx(7), sy(13), sx(15), sy(13), sx(5), sy(30), C_TEXT);
  }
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
      {"Batteria", batteryText()}, {"WiFi", wifiName},
      {"Segnale", rssi},           {"Memoria libera", memoryText()},
      {"Sonno", sleepText()},      {"Schermo", screenText()},
  };
  const Row right[] = {
      {"Orologio", clockText()}, {"Meteo", weatherText()}, {"Notizie", newsText()},
      {"Citazione", quoteText()}, {"Foto", photoText()},
  };
  const int leftRows = sizeof(left) / sizeof(left[0]);
  const int rightRows = sizeof(right) / sizeof(right[0]);

  const int rows = leftRows;
  const int top = py + 64, rowH = 34;  // sotto restano le righe delle fonti
  const int colW = pw / 2;
  const int labelW = 160;
  canvas.drawFastVLine(px + colW, top + 4, rowH * rows - 8, C_GRID);

  for (int c = 0; c < 2; c++) {
    const Row* col = c == 0 ? left : right;
    const int n = c == 0 ? leftRows : rightRows;
    const int x = px + c * colW + 22;
    for (int i = 0; i < n; i++) {
      const int y = top + i * rowH + rowH / 2;
      drawText(col[i].label, x, y, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
      drawText(col[i].value.c_str(), x + labelW, y, ML_DATUM, FS_LABEL, C_TEXT, C_PANEL);
      if (c == 0 && i == 0) {
        drawPowerIcon(x + labelW + estimateTextWidth(col[i].value, FS_LABEL) + 14, y);
      }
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
  const String pokemon = hostOf(POKEMON_URL);
  const int srcRows = 4;
  const Row sources[2][srcRows] = {
      {{"Ora", ntp}, {"Meteo", weather}, {"Notizie", news}, {"", ""}},
      {{"Citazione", quote}, {"Foto", photo}, {"Parola", word}, {"Pokémon", pokemon}},
  };
  const int srcTop = top + rows * rowH + 6, srcH = 26;
  canvas.drawFastHLine(px + 20, srcTop - 3, pw - 40, C_GRID);
  for (int c = 0; c < 2; c++) {
    const int x = px + c * colW + 22;
    for (int i = 0; i < srcRows; i++) {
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
