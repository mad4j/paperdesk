#include "ui.h"
#include <M5EPD.h>
#include "display.h"

// Giorno (aaaammgg) disegnato l'ultima volta nel calendario e nella citazione. Il canvas
// non sopravvive al deep sleep, ma lo schermo si': cambiando solo l'ora e i valori della
// barra in alto basta aggiornare quella fascia.
static RTC_DATA_ATTR int32_t drawnDay = 0;

static int32_t currentDay() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  return d.year * 10000 + d.mon * 100 + d.day;
}

void render(bool full) {
  ensureAllFonts();
  canvas.fillCanvas(0);
  drawClockPanel();
  drawnDay = currentDay();
  pushScreen(full);
}

void renderBatteryEmpty() {
  ensureAllFonts();
  canvas.fillCanvas(0);
  drawText("Batteria scarica", W / 2, H / 2 - 40, MC_DATUM, FS_TIME, C_TEXT, 0);
  drawText("Collega il cavo USB per ricaricare", W / 2, H / 2 + 50, MC_DATUM, FS_VALUE / 2,
           C_TEXT_SOFT, 0);
  drawnDay = 0;  // al riavvio calendario e citazione vanno ridisegnati
  pushScreen(true);
}

void renderHeader(bool full) {
  // cambio di giorno (o schermo mai disegnato): calendario e citazione vanno rifatti
  if (drawnDay != currentDay()) {
    render(full);
    return;
  }
  canvas.fillRect(0, 0, W, HEADER_H, 0);
  drawHeader();
  pushTopStrip(HEADER_H, full);
}
