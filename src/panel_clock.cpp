// Pannello "Orologio": ora, data, temperatura, umidita', batteria, stato WiFi
// e grafici dell'andamento di temperatura e umidita'.

#include "ui.h"
#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "history.h"
#include "net.h"
#include "power.h"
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

static void drawHeader() {
  rtc_time_t t;
  rtc_date_t d;
  M5.RTC.getTime(&t);
  M5.RTC.getDate(&d);

  char buf[48];

  drawPanel(15, 8, 260, 112);
  drawPanel(285, 8, 215, 112);
  drawPanel(510, 8, 140, 112);  // umidita' (mai oltre il 99%: due cifre)
  drawPanel(660, 8, 133, 112);  // previsione meteo di oggi
  drawPanel(803, 8, 142, 112);  // batteria e stato
  canvas.drawFastVLine(875, 24, 80, C_GRID);  // separa la batteria dalle icone di stato

  drawWeatherIcon(660 + 133 / 2, 64, weatherCode, C_TEXT);
  drawStatusPanel(875, 70);

  // ora e data
  snprintf(buf, sizeof(buf), "%02d:%02d", (int)t.hour, (int)t.min);
  drawText(buf, 35, 12, TL_DATUM, FS_TIME, C_TEXT, C_PANEL);

  snprintf(buf, sizeof(buf), "%s %d %s %d", DAYS[d.week % 7], (int)d.day,
           MONTHS[(d.mon + 11) % 12], (int)d.year);
  drawText(buf, 35, 84, TL_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);

  // temperatura e umidita' correnti
  snprintf(buf, sizeof(buf), "%.1f", curTemp);
  drawValue(buf, "\u00B0C", 305, 16);
  snprintf(buf, sizeof(buf), "%.0f", min(curHum, 99.0f));
  drawValue(buf, "%", 530, 16);

  drawText("Temperatura", 305, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  drawText("Umidit\u00E0", 530, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);

  drawBattery(803);
}

static void drawBar(int x, int baseY, int w, int h, uint8_t color) {
  if (h < 1) h = 1;
  if (h >= 6) {
    canvas.fillRoundRect(x, baseY - h, w, h, 2, color);
  } else {
    canvas.fillRect(x, baseY - h, w, h, color);
  }
}

// Grafico a barre giornaliero (asse X = ore del giorno): per ogni ora una barra
// per ieri e una per oggi, affiancate. L'asse Y si adatta ai dati: arrotondato
// a multipli di `snap`, con ampiezza minima `minSpan`, limitato a [limLo, limHi].
static void drawChart(const char* title, int px, int py, int pw, int ph,
                      const int16_t* today, const int16_t* prev, float snap,
                      float minSpan, float limLo, float limHi, int decimals) {
  char buf[32];
  drawText(title, px - 60, py - 46, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  // legenda
  int lx = px + pw - 150, ly = py - 30;
  canvas.fillRoundRect(lx, ly - 7, 14, 14, 3, C_BAR_PREV);
  drawText("ieri", lx + 20, ly, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  lx += 80;
  canvas.fillRoundRect(lx, ly - 7, 14, 14, 3, C_BAR_TODAY);
  drawText("oggi", lx + 20, ly, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);

  float avgToday[24], avgPrev[24];
  hourlyAverage(today, avgToday);
  hourlyAverage(prev, avgPrev);

  // intervallo dell'asse Y su entrambe le serie
  float lo = 1e9f, hi = -1e9f;
  for (int h = 0; h < 24; h++) {
    for (float v : {avgToday[h], avgPrev[h]}) {
      if (isnan(v)) continue;
      lo = min(lo, v);
      hi = max(hi, v);
    }
  }
  if (hi < lo) {
    lo = 0;
    hi = minSpan;
  }
  float mid = (lo + hi) / 2;
  if (hi - lo < minSpan) {
    lo = mid - minSpan / 2;
    hi = mid + minSpan / 2;
  }
  lo = floorf(lo / snap) * snap - snap;  // un gradino sotto il minimo: la barra piu' bassa resta visibile
  hi = ceilf(hi / snap) * snap;
  if (lo < limLo) lo = limLo;
  if (hi > limHi) hi = limHi;
  if (hi <= lo) hi = lo + snap;

  // griglia orizzontale e valori sull'asse Y
  for (int k = 0; k < 3; k++) {
    int y = py + ph - k * ph / 2;
    if (k > 0) canvas.drawFastHLine(px, y, pw, C_GRID);
    snprintf(buf, sizeof(buf), "%.*f", decimals, lo + k * (hi - lo) / 2);
    drawText(buf, px - 8, y, MR_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }

  // barre: ieri (grigio chiaro) a sinistra, oggi (grigio scuro) a destra;
  // l'ora corrente e' evidenziata con il tono piu' scuro
  const int baseY = py + ph;
  const int nowHour = currentSlot() * SAMPLE_INTERVAL_MIN / 60;
  for (int h = 0; h < 24; h++) {
    int x0 = px + h * pw / 24;
    int slotW = px + (h + 1) * pw / 24 - x0;
    int bw = (slotW - 3) / 2;
    float v[2] = {avgPrev[h], avgToday[h]};
    for (int s = 0; s < 2; s++) {
      if (isnan(v[s])) continue;
      float c = constrain(v[s], lo, hi);
      int bh = (int)((c - lo) / (hi - lo) * (ph - 4));
      uint8_t color = s == 0 ? C_BAR_PREV : (h == nowHour ? C_BAR_NOW : C_BAR_TODAY);
      drawBar(x0 + 1 + s * (bw + 1), baseY, bw, bh, color);
    }
  }

  // linea di base e ore del giorno
  canvas.drawFastHLine(px, baseY, pw, C_BORDER);
  for (int h = 0; h <= 24; h += 6) {
    int x = px + h * pw / 24;
    canvas.drawFastVLine(x, baseY, 5, C_BORDER);
    snprintf(buf, sizeof(buf), "%02d", h);
    drawText(buf, x, baseY + 8, TC_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }
}

void drawClockPanel() {
  drawHeader();
  drawPanel(15, 132, 460, 370);
  drawPanel(485, 132, 460, 370);
  drawChart("Temperatura", 90, 190, 375, 270, hist.temp, hist.tempPrev, 1.0f,
            4.0f, -50.0f, 100.0f, 1);
  drawChart("Umidit\u00E0", 560, 190, 375, 270, hist.hum, hist.humPrev, 5.0f, 10.0f,
            0.0f, 100.0f, 0);
}
