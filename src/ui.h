#pragma once

// Pagine, in ordine di scorrimento con la ghiera laterale.
enum Page { PAGE_HOME, PAGE_NEWS, PAGE_ART, PAGE_CALENDAR, PAGE_COUNT };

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
void drawNewsPanel();
void drawArtPanel();

// Sceglie algoritmo e seme della prossima composizione della pagina Arte.
void artNext();
void drawCalendar(int x, int y, int w, int h);
// Calendario annuale, da disegnare sul canvas verticale (beginPortrait() in display.h).
void drawYearCalendar();
void drawFortuneCard(int x, int y, int w, int h);
void drawNewsCard(int x, int y, int w, int h);
