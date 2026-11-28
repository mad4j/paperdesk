// Calendario: titolo con la data completa, poi il mese corrente (settimane da lunedi') piu' la settimana precedente e
// la successiva in tono attenuato. Il giorno di oggi e' cerchiato e le festivita'
// italiane hanno uno sfondo grigio (il cerchio si sovrappone allo sfondo).

#include "ui.h"
#include <M5EPD.h>
#include "display.h"

static const char* MONTH_NAMES[] = {"Gennaio", "Febbraio", "Marzo",     "Aprile",
                                    "Maggio",  "Giugno",   "Luglio",    "Agosto",
                                    "Settembre", "Ottobre", "Novembre", "Dicembre"};
static const char* WEEKDAYS[] = {"Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};
static const char* WEEKDAYS_FULL[] = {"Luned\u00EC", "Marted\u00EC", "Mercoled\u00EC", "Gioved\u00EC",
                                      "Venerd\u00EC", "Sabato", "Domenica"};

// Giorni dall'epoca (1970-01-01) di una data del calendario gregoriano.
static int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static void civilFromDays(int32_t z, int& y, int& m, int& d) {
  z += 719468;
  int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  int doe = z - era * 146097;
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = yoe + era * 400;
  int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y += m <= 2;
}

static int daysInMonth(int y, int m) {
  return (int)(daysFromCivil(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - daysFromCivil(y, m, 1));
}

// Pasqua (calendario gregoriano, algoritmo di Meeus/Jones/Butcher).
static int32_t easterDays(int y) {
  int a = y % 19, b = y / 100, c = y % 100;
  int d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30;
  int i = c / 4, k = c % 4;
  int l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  int month = (h + l - 7 * m + 114) / 31;
  int day = (h + l - 7 * m + 114) % 31 + 1;
  return daysFromCivil(y, month, day);
}

// Festivita' nazionali italiane, Pasqua e Lunedi' dell'Angelo comprese.
static bool isHoliday(int32_t days, int y, int m, int d) {
  static const uint8_t FIXED[][2] = {{1, 1}, {6, 1},  {25, 4}, {1, 5},  {2, 6},
                                     {15, 8}, {1, 11}, {8, 12}, {25, 12}, {26, 12}};
  for (const auto& f : FIXED) {
    if (d == f[0] && m == f[1]) return true;
  }
  int32_t easter = easterDays(y);
  return days == easter || days == easter + 1;
}

void drawCalendar(int px, int py, int pw, int ph) {
  rtc_date_t today;
  M5.RTC.getDate(&today);
  const int32_t todayDays = daysFromCivil(today.year, today.mon, today.day);

  drawPanel(px, py, pw, ph);

  char buf[32];
  snprintf(buf, sizeof(buf), "%s %d %s %d", WEEKDAYS_FULL[(todayDays + 3) % 7], (int)today.day,
           MONTH_NAMES[(today.mon + 11) % 12], (int)today.year);
  drawText(buf, px + 22, py + 14, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  // prima riga = settimana che precede il mese, ultima = settimana che lo segue
  const int32_t first = daysFromCivil(today.year, today.mon, 1);
  const int32_t last = first + daysInMonth(today.year, today.mon) - 1;
  const int32_t start = first - (first + 3) % 7 - 7;  // (giorni + 3) % 7: 0 = lunedi'
  const int32_t end = last + (6 - (last + 3) % 7) + 7;
  const int rows = (int)(end - start + 1) / 7;

  const int colW = (pw - 30) / 7;
  const int x0 = px + 15;
  const int headY = py + 56;
  for (int c = 0; c < 7; c++) {
    drawText(WEEKDAYS[c], x0 + c * colW + colW / 2, headY, TC_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }
  canvas.drawFastHLine(px + 20, headY + 26, pw - 40, C_GRID);

  const int gridY = headY + 32;
  const int rowH = min(40, (py + ph - 12 - gridY) / rows);
  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < 7; c++) {
      int32_t days = start + r * 7 + c;
      int y, m, d;
      civilFromDays(days, y, m, d);

      const bool inMonth = days >= first && days <= last;
      const bool isToday = days == todayDays;
      const bool holiday = isHoliday(days, y, m, d);

      const int cx = x0 + c * colW + colW / 2;
      const int top = gridY + r * rowH;
      uint8_t fg = inMonth ? C_TEXT : (holiday ? C_TEXT_SOFT : C_BAR_PREV);
      uint8_t bg = C_PANEL;
      if (holiday) bg = inMonth ? C_BAR_PREV : C_GRID;
      if (bg != C_PANEL) canvas.fillRoundRect(cx - 22, top + 2, 44, rowH - 4, 8, bg);

      snprintf(buf, sizeof(buf), "%d", d);
      drawText(buf, cx, top + (rowH - FS_LABEL) / 2, TC_DATUM, FS_LABEL, fg, bg);

      // cerchio attorno al giorno corrente: si sovrappone allo sfondo delle festivita'
      if (isToday) {
        const int cy = top + rowH / 2 - FS_LABEL * 14 / 100;  // le cifre stanno sopra il centro del corpo
        const int radius = min(colW / 2 - 4, rowH * 2 / 3);  // puo' sconfinare nelle righe vicine
        for (int t = 0; t < 3; t++) canvas.drawCircle(cx, cy, radius - t, C_TEXT);
      }
    }
  }
}
