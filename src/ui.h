#pragma once

// Pagine, in ordine di scorrimento con la ghiera laterale.
enum Page { PAGE_HOME, PAGE_NEWS, PAGE_PHOTO, PAGE_POKEMON, PAGE_ART, PAGE_CALENDAR, PAGE_STATUS, PAGE_COUNT };

// Pagina mostrata (in memoria RTC: sopravvive al deep sleep).
extern int currentPage;

// Ridisegna lo schermo e lo aggiorna. Con `full` fa un refresh completo.
void render(bool full = false);

// Schermata di batteria scarica, lasciata sul display quando il dispositivo si spegne.
void renderBatteryEmpty();

// Altezza della fascia in alto occupata dalla barra di stato.
constexpr int HEADER_H = 128;

// Aggiorna solo la barra in alto (ora, valori, meteo, batteria, icone di stato);
// ridisegna tutto se il giorno e' cambiato dall'ultimo disegno completo.
// Richiede che il canvas sia gia' creato (anche vuoto).
void renderHeader(bool full = false);

// Parti della schermata (un file ciascuna).
void drawHeader();
void drawClockPanel();
// Pagina Notizie: da disegnare sul canvas verticale (beginPortrait() in display.h).
void drawNewsPanel();
void drawArtPanel();
// Foto del giorno. Con `portrait` si disegna sul canvas verticale (beginPortrait()).
void drawPhotoPanel(bool portrait = false);
void drawStatusPanel();

// Pagine che tornano alla Home dopo NEWS_PAGE_TIMEOUT_MIN minuti (Arte ha il suo tempo,
// ART_REFRESH_MIN, e si rigenera da sola).
inline bool isTimedPage(int page) {
  return page == PAGE_ART || page == PAGE_STATUS;
}

// Pagine a tutto schermo che nessun aggiornamento periodico deve ridisegnare.
inline bool isStaticFullScreenPage(int page) {
  return page == PAGE_NEWS || page == PAGE_ART || page == PAGE_CALENDAR || page == PAGE_PHOTO ||
         page == PAGE_POKEMON;
}

// Sceglie algoritmo e seme della prossima composizione della pagina Arte.
void artNext();
void drawCalendar(int x, int y, int w, int h);
// Calendario annuale, da disegnare sul canvas verticale (beginPortrait() in display.h).
void drawYearCalendar();
void drawFortuneCard(int x, int y, int w, int h);
void drawStatusCard(int x, int y, int w, int h);
