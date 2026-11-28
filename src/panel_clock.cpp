// Schermata "Orologio": barra in alto (ora, data, temperatura, umidita', meteo,
// batteria, stato WiFi) e, sotto, calendario e citazione del giorno.

#include "ui.h"
#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "net.h"
#include "power.h"
#include "sensor.h"
#include "timekeeping.h"
#include "weather.h"

static const char* DAYS[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
static const char* MONTHS[] = {"Gen", "Feb", "Mar", "Apr", "Mag", "Giu",
                               "Lug", "Ago", "Set", "Ott", "Nov", "Dic"};

// Fulmine (icona "in carica") alto `h` px (largo circa la meta'), origine in alto a sinistra.
static void drawBolt(int x, int y, int h, uint8_t color) {
  auto sx = [&](int v) { return x + v * h / 30; };
  auto sy = [&](int v) { return y + v * h / 30; };
  canvas.fillTriangle(sx(11), sy(0), sx(1), sy(17), sx(9), sy(17), color);
  canvas.fillTriangle(sx(7), sy(13), sx(15), sy(13), sx(5), sy(30), color);
}

// Glifo orologio (quadrante con lancette) centrato in (cx, cy).
static void drawClockGlyph(int cx, int cy, uint8_t color) {
  canvas.fillCircle(cx, cy, 16, color);
  canvas.fillCircle(cx, cy, 12, C_PANEL);
  canvas.drawLine(cx, cy, cx, cy - 9, 3, color);      // lancetta dei minuti
  canvas.drawLine(cx, cy, cx + 6, cy + 3, 3, color);  // lancetta delle ore
}

// Glifo Wi-Fi (punto e tre archi) con il punto in (cx, cy); barrato se `off`.
static void drawWifiGlyph(int cx, int cy, uint8_t color, bool off) {
  canvas.fillCircle(cx, cy, 3, color);
  for (int r = 10; r <= 26; r += 8) {
    for (float a = 225 * DEG_TO_RAD; a <= 315 * DEG_TO_RAD; a += 0.05f) {
      canvas.fillCircle(cx + lroundf(r * cosf(a)), cy + lroundf(r * sinf(a)), 2, color);
    }
  }
  if (off) {  // barra con un bordo chiaro per staccarla dagli archi
    canvas.drawLine(cx - 18, cy - 30, cx + 18, cy + 6, 6, C_PANEL);
    canvas.drawLine(cx - 18, cy - 30, cx + 18, cy + 6, 3, C_TEXT_SOFT);
  }
}

// Pannello di stato a destra: Wi-Fi (scuro mentre e' collegato, chiaro
// e barrato se non configurato o se l'ultima sincronizzazione e' fallita) e,
// sotto, l'icona di sincronizzazione dell'orologio, visibile solo mentre sincronizza.
static void drawStatusPanel(int px, int pw) {
  const int cx = px + pw / 2;
  bool off = wifiSsid.length() == 0 || !lastSyncOk;
  uint8_t color = wifiLinked ? C_TEXT : (off ? C_BAR_PREV : C_TEXT_SOFT);
  drawWifiGlyph(cx, 50, color, off && !wifiLinked);

  if (syncing) drawClockGlyph(cx, 92, C_TEXT);
}

// Batteria: icona compatta con il livello di carica (e il fulmine al centro quando
// e' in carica) e, sotto, la percentuale in tono discreto. Centrata nella sezione di
// sinistra del pannello, larga 72 px a partire da `px`.
static void drawBattery(int px) {
  const int bw = 52, bh = 28;
  const int bx = px + 36 - (bw + 5) / 2, by = 34;
  int pct = batteryPct();

  canvas.drawRoundRect(bx, by, bw, bh, 6, C_TEXT);
  canvas.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 5, C_TEXT);
  canvas.fillRoundRect(bx + bw, by + 8, 5, 12, 2, C_TEXT);
  int fw = max(pct > 0 ? 3 : 0, (bw - 8) * pct / 100);
  if (fw > 0) {
    // in carica il riempimento e' chiaro, per far risaltare il fulmine
    canvas.fillRoundRect(bx + 4, by + 4, fw, bh - 8, 3, charging ? C_BAR_PREV : C_BAR_TODAY);
  }
  if (charging) drawBolt(bx + (bw - 11) / 2, by + 3, 22, C_TEXT);

  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  drawText(buf, bx + (bw + 5) / 2, by + bh + 8, TC_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
}

// Temperatura: parte intera grande, cifra decimale piu' piccola (allineata alla linea
// di base) e unita' in alto, come per gli altri valori. Il margine di qualche pixel
// evita che lo sfondo di un pezzo cancelli l'ultima cifra del precedente.
static void drawTemperature(float temp, int x, int y) {
  char buf[12];
  snprintf(buf, sizeof(buf), "%.1f", constrain(temp, -99.9f, 99.9f));
  char* dot = strchr(buf, '.');
  char frac[4] = ".0";
  if (dot) {
    strncpy(frac, dot, sizeof(frac) - 1);
    *dot = 0;
  }
  int w = drawText(buf, x, y, TL_DATUM, FS_VALUE, C_TEXT, C_PANEL);
  // le cifre poggiano sulla linea di base a ~99% del corpo: si allinea il fondo
  int wf = drawText(frac, x + w + 2, y + (FS_VALUE - FS_DECIMAL) * 99 / 100, TL_DATUM,
                    FS_DECIMAL, C_TEXT, C_PANEL);
  const int topShift = (FS_VALUE - FS_UNIT) * 27 / 100;
  drawText("\u00B0C", x + w + wf + 6, y + topShift, TL_DATUM, FS_UNIT, C_TEXT, C_PANEL);
}

static void drawHeader() {
  rtc_time_t t;
  rtc_date_t d;
  M5.RTC.getTime(&t);
  M5.RTC.getDate(&d);

  char buf[48];

  drawPanel(15, 8, 260, 112);
  drawPanel(285, 8, 190, 112);  // temperatura (mai oltre 99.9)
  drawPanel(485, 8, 140, 112);  // umidita' (mai oltre il 99%: due cifre)
  drawPanel(635, 8, 158, 112);  // previsione meteo di oggi
  drawPanel(803, 8, 142, 112);  // batteria e stato
  canvas.drawFastVLine(875, 24, 80, C_GRID);  // separa la batteria dalle icone di stato

  drawWeatherIcon(635 + 158 / 2, 64, weatherCode, C_TEXT);
  drawStatusPanel(875, 70);

  // ora e data
  snprintf(buf, sizeof(buf), "%02d:%02d", (int)t.hour, (int)t.min);
  drawText(buf, 35, 12, TL_DATUM, FS_TIME, C_TEXT, C_PANEL);

  snprintf(buf, sizeof(buf), "%s %d %s %d", DAYS[d.week % 7], (int)d.day,
           MONTHS[(d.mon + 11) % 12], (int)d.year);
  drawText(buf, 35, 84, TL_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);

  // temperatura e umidita' correnti
  drawTemperature(curTemp, 305, 16);
  snprintf(buf, sizeof(buf), "%.0f", min(curHum, 99.0f));
  drawValue(buf, "%", 505, 16);

  drawText("Temperatura", 305, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  drawText("Umidit\u00E0", 505, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);

  drawBattery(803);
}

void drawClockPanel() {
  drawHeader();
  drawCalendar(15, 132, 460, 370);
  drawFortuneCard(485, 132, 460, 370);
}
