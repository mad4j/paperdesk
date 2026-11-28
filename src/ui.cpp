#include "ui.h"
#include "display.h"

void render(bool full) {
  canvas.fillCanvas(0);
  drawClockPanel();
  pushScreen(full);
}
