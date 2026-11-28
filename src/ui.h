#pragma once

// Ridisegna lo schermo e lo aggiorna. Con `full` fa un refresh completo.
void render(bool full = false);

// Parti della schermata (un file ciascuna).
void drawClockPanel();
void drawCalendar(int x, int y, int w, int h);
void drawFortuneCard(int x, int y, int w, int h);
