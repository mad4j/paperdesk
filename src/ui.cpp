#include "ui.h"
#include "config.h"
#include "display.h"

RTC_DATA_ATTR int curPanel = PANEL_CLOCK;

static uint32_t bulletsUntil = 0;  // millis() di scomparsa dei puntini; 0 = nascosti

// Un puntino per pannello, in fondo allo schermo; quello pieno e' il pannello corrente.
static void drawBullets() {
  const int r = 6, gap = 28, y = 522;
  int x0 = W / 2 - (PANEL_COUNT - 1) * gap / 2;
  for (int i = 0; i < PANEL_COUNT; i++) {
    canvas.fillCircle(x0 + i * gap, y, r, i == curPanel ? C_TEXT : C_BAR_PREV);
  }
}

void render(bool full) {
  canvas.fillCanvas(0);
  if (curPanel == PANEL_FORTUNE) {
    drawFortunePanel();
  } else {
    drawClockPanel();
  }
  if (bulletsUntil != 0) drawBullets();
  pushScreen(full);
}

bool changePanel(int dir, bool wrap) {
  int next = curPanel + dir;
  next = wrap ? (next + PANEL_COUNT) % PANEL_COUNT : constrain(next, 0, PANEL_COUNT - 1);
  bool changed = next != curPanel;
  curPanel = next;

  bulletsUntil = millis() + BULLETS_HIDE_MS;
  if (bulletsUntil == 0) bulletsUntil = 1;
  render(changed);  // cambio pannello: refresh completo, per non lasciare tracce del precedente
  return changed;
}

uint32_t uiPendingMs() {
  if (bulletsUntil == 0) return 0;
  int32_t left = (int32_t)(bulletsUntil - millis());
  return left > 0 ? (uint32_t)left : 1;
}

void uiTick() {
  if (bulletsUntil != 0 && (int32_t)(millis() - bulletsUntil) >= 0) {
    bulletsUntil = 0;
    render(false);
  }
}
