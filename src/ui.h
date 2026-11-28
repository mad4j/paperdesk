#pragma once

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
void drawCalendar(int x, int y, int w, int h);
void drawFortuneCard(int x, int y, int w, int h);
