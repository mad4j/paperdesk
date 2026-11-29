#include "ui.h"
#include <M5EPD.h>
#include "display.h"

// Giorno (aaaammgg) e pagina disegnati l'ultima volta. Il canvas non sopravvive al deep
// sleep, ma lo schermo si': cambiando solo l'ora e i valori della barra in alto basta
// aggiornare quella fascia.
static RTC_DATA_ATTR int32_t drawnDay = 0;
static RTC_DATA_ATTR int drawnPage = PAGE_HOME;
RTC_DATA_ATTR int currentPage = PAGE_HOME;

static int32_t currentDay() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  return d.year * 10000 + d.mon * 100 + d.day;
}

void render(bool full) {
  ensureAllFonts();
  canvas.fillCanvas(0);
  if (currentPage == PAGE_NEWS) drawNewsPanel();
  else if (currentPage == PAGE_ART) drawArtPanel();
  else drawClockPanel();
  drawnDay = currentDay();
  drawnPage = currentPage;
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
  // la pagina Arte e' a tutto schermo: niente barra da aggiornare, l'immagine resta
  if (currentPage == PAGE_ART && drawnPage == PAGE_ART) return;
  // cambio di giorno o di pagina (o schermo mai disegnato): il resto va rifatto
  if (drawnDay != currentDay() || drawnPage != currentPage) {
    render(full);
    return;
  }
  canvas.fillRect(0, 0, W, HEADER_H, 0);
  drawHeader();
  pushTopStrip(HEADER_H, full);
}
