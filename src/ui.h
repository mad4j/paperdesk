#pragma once

#include <Arduino.h>

// Pannelli dell'applicazione, in ordine: si passa dall'uno all'altro con il tocco
// (meta' schermo) o con il tasto centrale.
enum Panel { PANEL_CLOCK = 0, PANEL_FORTUNE = 1, PANEL_COUNT = 2 };

extern int curPanel;

// Ridisegna il pannello corrente (e i puntini, se visibili) e aggiorna lo schermo.
void render(bool full = false);

// Passa al pannello successivo (dir > 0) o precedente (dir < 0). Con `wrap` dall'ultimo
// si torna al primo, altrimenti si resta fermi ai bordi. I puntini compaiono comunque.
// Restituisce true se il pannello e' cambiato.
bool changePanel(int dir, bool wrap);

// Millisecondi prima che i puntini scompaiano (0 = nessuna azione in sospeso).
uint32_t uiPendingMs();

// Nasconde i puntini quando e' scaduto il loro tempo.
void uiTick();

// Pannelli (un file ciascuno).
void drawClockPanel();
void drawFortunePanel();
