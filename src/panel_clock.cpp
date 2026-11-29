// Schermata "Orologio": barra in alto (ora, temperatura, umidita', meteo,
// batteria, stato WiFi) e, sotto, calendario e citazione del giorno.

#include "ui.h"
#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "history.h"
#include "net.h"
#include "power.h"
#include "sensor.h"
#include "timekeeping.h"
#include "weather.h"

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

// Triangolo di avviso con punto esclamativo, centrato in (cx, cy): dati/ora obsoleti.
static void drawWarningGlyph(int cx, int cy, uint8_t color) {
  canvas.fillTriangle(cx, cy - 18, cx - 20, cy + 14, cx + 20, cy + 14, color);
  canvas.fillTriangle(cx, cy - 10, cx - 13, cy + 10, cx + 13, cy + 10, C_PANEL);
  canvas.fillRoundRect(cx - 2, cy - 4, 4, 9, 1, color);
  canvas.fillCircle(cx, cy + 8, 2, color);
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

// Segno di spunta in un cerchio, centrato in (cx, cy): tutto sincronizzato.
static void drawCheckGlyph(int cx, int cy, uint8_t color) {
  canvas.fillCircle(cx, cy, 16, color);
  canvas.fillCircle(cx, cy, 12, C_PANEL);
  canvas.drawLine(cx - 8, cy + 1, cx - 3, cy + 7, 3, color);
  canvas.drawLine(cx - 3, cy + 7, cx + 8, cy - 6, 3, color);
}

// Nuvola: previsione meteo.
static void drawCloudGlyph(int cx, int cy, uint8_t color) {
  canvas.fillCircle(cx - 10, cy + 4, 8, color);
  canvas.fillCircle(cx - 1, cy - 4, 11, color);
  canvas.fillCircle(cx + 10, cy + 3, 9, color);
  canvas.fillRect(cx - 10, cy + 4, 21, 8, color);
}

// Giornale: notizie.
static void drawNewsGlyph(int cx, int cy, uint8_t color) {
  canvas.fillRoundRect(cx - 17, cy - 15, 34, 30, 3, color);
  canvas.fillRect(cx - 14, cy - 12, 28, 24, C_PANEL);
  canvas.fillRect(cx - 11, cy - 9, 10, 9, color);  // titolo/foto
  for (int i = 0; i < 3; i++) canvas.fillRect(cx + 3, cy - 9 + i * 5, 9, 2, color);
  canvas.fillRect(cx - 11, cy + 4, 23, 2, color);
  canvas.fillRect(cx - 11, cy + 8, 23, 2, color);
}

// Fumetto con le virgolette: citazione del giorno.
static void drawQuoteGlyph(int cx, int cy, uint8_t color) {
  canvas.fillRoundRect(cx - 17, cy - 15, 34, 26, 7, color);
  canvas.fillTriangle(cx - 9, cy + 8, cx - 1, cy + 8, cx - 11, cy + 17, color);
  for (int i = 0; i < 2; i++) {
    const int qx = cx - 7 + i * 12;
    canvas.fillCircle(qx, cy - 5, 4, C_PANEL);
    canvas.fillTriangle(qx - 4, cy - 5, qx + 4, cy - 5, qx - 4, cy + 3, C_PANEL);
  }
}

// Cornice con sole e montagne: foto del giorno.
static void drawPhotoGlyph(int cx, int cy, uint8_t color) {
  canvas.fillRoundRect(cx - 18, cy - 14, 36, 28, 3, color);
  canvas.fillRect(cx - 15, cy - 11, 30, 22, C_PANEL);
  canvas.fillCircle(cx + 8, cy - 4, 3, color);
  canvas.fillTriangle(cx - 13, cy + 10, cx - 4, cy - 3, cx + 5, cy + 10, color);
  canvas.fillTriangle(cx, cy + 10, cx + 7, cy + 2, cx + 14, cy + 10, color);
}

// Icone di stato sotto la batteria: Wi-Fi a sinistra (scuro mentre e' collegato,
// chiaro e barrato se non configurato o se l'ultima sincronizzazione e' fallita) e a
// destra l'icona di sincronizzazione: mentre si scarica un dato mostra quale (orologio,
// meteo, notizie, citazione, foto); a riposo un segno di spunta se e' tutto sincronizzato,
// un triangolo di avviso se la sincronizzazione non e' riuscita e i dati sono obsoleti.
// `cx` e' il centro del pannello.
static void drawStatusIcons(int cx) {
  bool off = wifiSsid.length() == 0 || !lastSyncOk;
  uint8_t wifiColor = wifiLinked ? C_TEXT : (off ? C_BAR_PREV : C_TEXT_SOFT);
  drawWifiGlyph(cx - 22, 98, wifiColor, off && !wifiLinked);

  const int ix = cx + 22, iy = 86;
  switch (syncTask) {
    case SYNC_CLOCK: drawClockGlyph(ix, iy, C_TEXT); break;
    case SYNC_WEATHER: drawCloudGlyph(ix, iy, C_TEXT); break;
    case SYNC_NEWS: drawNewsGlyph(ix, iy, C_TEXT); break;
    case SYNC_QUOTE: drawQuoteGlyph(ix, iy, C_TEXT); break;
    case SYNC_PHOTO: drawPhotoGlyph(ix, iy, C_TEXT); break;
    default:
      if (off) drawWarningGlyph(ix, iy, C_TEXT);
      else drawCheckGlyph(ix, iy, C_TEXT_SOFT);
  }
}

// Batteria: icona compatta con il livello di carica (e il fulmine al centro quando
// e' in carica), centrata orizzontalmente in `cx`, in alto nel pannello.
static void drawBattery(int cx) {
  const int bw = 52, bh = 28;
  const int bx = cx - (bw + 5) / 2, by = 22;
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
  // la linea di base del Lato Bold sta a ~82% del corpo (il resto e' la discesa della
  // "g"): si allineano le basi, non i fondi dei corpi
  int wf = drawText(frac, x + w + 2, y + (FS_VALUE - FS_DECIMAL) * 82 / 100, TL_DATUM,
                    FS_DECIMAL, C_TEXT, C_PANEL);
  const int topShift = (FS_VALUE - FS_UNIT) * 27 / 100;
  drawText("\u00B0C", x + w + wf + 6, y + topShift, TL_DATUM, FS_UNIT, C_TEXT, C_PANEL);
}

// Riquadro meteo: icona grande a sinistra, a destra in colonna (allineati a destra)
// massima, minima e probabilita' di pioggia.
static void drawWeather(int x) {
  const int ix = x + 63, right = x + 182;
  drawWeatherIcon(ix, 8 + 112 / 2, weatherCode, C_TEXT);  // centro verticale del pannello
  char buf[16];
  if (weatherTempMax != WEATHER_TEMP_UNKNOWN) {
    snprintf(buf, sizeof(buf), "%d\u00B0", weatherTempMax);
    drawText(buf, right, 16, TR_DATUM, FS_DATE, C_TEXT, C_PANEL);
  }
  if (weatherTempMin != WEATHER_TEMP_UNKNOWN) {
    snprintf(buf, sizeof(buf), "%d\u00B0", weatherTempMin);
    drawText(buf, right, 49, TR_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
  }
  if (weatherRainPct >= 0) {
    // come l'umidita': cifre normali e simbolo % piccolo, allineato in alto
    const int unitW = 16;
    drawText("%", right, 82 + (FS_DATE - FS_PCT) * 27 / 100, TR_DATUM, FS_PCT, C_TEXT_SOFT,
             C_PANEL);
    snprintf(buf, sizeof(buf), "%d", weatherRainPct);
    drawText(buf, right - unitW, 82, TR_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
  }
}

void drawHeader() {
  rtc_time_t t;
  M5.RTC.getTime(&t);

  char buf[48];

  drawPanel(15, 8, 260, 112);
  drawPanel(285, 8, 190, 112);  // temperatura (mai oltre 99.9)
  drawPanel(485, 8, 140, 112);  // umidita' (mai oltre il 99%: due cifre)
  drawPanel(635, 8, 194, 112);  // previsione meteo di oggi
  drawPanel(839, 8, 106, 112);  // batteria e stato

  drawWeather(635);
  drawStatusIcons(839 + 106 / 2);

  // ora, centrata nel pannello (il datum MC centra il corpo del testo, non le sole cifre)
  snprintf(buf, sizeof(buf), "%02d:%02d", (int)t.hour, (int)t.min);
  drawText(buf, 15 + 260 / 2, 8 + 112 / 2, MC_DATUM, FS_TIME, C_TEXT, C_PANEL);

  // temperatura e umidita' correnti
  drawTemperature(curTemp, 305, 16);
  snprintf(buf, sizeof(buf), "%.0f", min(curHum, 99.0f));
  drawValue(buf, "%", 505, 16);

  // storico delle ultime 24 ore, nello spazio sotto i valori (dopo il testo, che
  // cancella un po' di sfondo sotto di se')
  historyDraw(HISTORY_TEMP, 305, 78, 150, 32);
  historyDraw(HISTORY_HUM, 505, 78, 100, 32);

  drawBattery(839 + 106 / 2);
}

void drawClockPanel() {
  drawHeader();
  drawCalendar(15, 132, 460, 393);
  drawFortuneCard(485, 132, 460, 393);
}
