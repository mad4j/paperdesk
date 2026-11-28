// Icone della previsione meteo, disegnate con primitive (stile pieno, come le altre
// icone del pannello). Il codice e' quello WMO restituito da Open-Meteo.

#include "weather.h"
#include "display.h"

// Nuvola larga ~40 px che si estende da cy-16 a cy+11; `g` la ingrossa di g pixel
// (serve per il contorno chiaro che la stacca da cio' che sta dietro).
static void cloudShape(int cx, int cy, int g, uint8_t color) {
  canvas.fillCircle(cx - 12, cy + 3, 8 + g, color);
  canvas.fillCircle(cx - 1, cy - 4, 12 + g, color);
  canvas.fillCircle(cx + 11, cy + 2, 9 + g, color);
  canvas.fillRect(cx - 12, cy + 2 - g, 24, 10 + 2 * g, color);
}

static void drawCloud(int cx, int cy, uint8_t color, bool outline) {
  if (outline) cloudShape(cx, cy, 3, C_PANEL);
  cloudShape(cx, cy, 0, color);
}

static void drawSun(int cx, int cy, int r, uint8_t color) {
  canvas.fillCircle(cx, cy, r, color);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    float c = cosf(a), s = sinf(a);
    canvas.drawLine(cx + lroundf(c * (r + 5)), cy + lroundf(s * (r + 5)),
                    cx + lroundf(c * (r + 11)), cy + lroundf(s * (r + 11)), 3, color);
  }
}

static void drawBoltIcon(int x, int y, uint8_t color) {  // 11x22 px, origine in alto a sinistra
  canvas.fillTriangle(x + 8, y, x + 1, y + 12, x + 6, y + 12, color);
  canvas.fillTriangle(x + 5, y + 9, x + 11, y + 9, x + 3, y + 22, color);
}

void drawWeatherIcon(int cx, int cy, int code, uint8_t color) {
  if (code < 0) {
    drawText("--", cx, cy, MC_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
    return;
  }

  if (code <= 1) {  // sereno / prevalentemente sereno
    drawSun(cx, cy, 11, color);
  } else if (code == 2) {  // parzialmente nuvoloso: sole dietro una nuvola
    drawSun(cx - 9, cy - 9, 8, color);
    drawCloud(cx + 4, cy + 4, color, true);
  } else if (code == 3) {  // coperto
    drawCloud(cx, cy - 2, color, false);
  } else if (code == 45 || code == 48) {  // nebbia
    for (int i = 0; i < 4; i++) {
      int w = i % 2 ? 30 : 40;
      canvas.fillRoundRect(cx - w / 2, cy - 15 + i * 10, w, 5, 2, color);
    }
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {  // neve
    drawCloud(cx, cy - 8, color, false);
    for (int i = 0; i < 3; i++) {
      canvas.fillCircle(cx - 12 + i * 12, cy + 12 + (i % 2) * 6, 3, color);
    }
  } else if (code >= 95) {  // temporale
    drawCloud(cx, cy - 8, color, false);
    drawBoltIcon(cx - 5, cy + 5, color);
  } else {  // pioggerella, pioggia, rovesci
    drawCloud(cx, cy - 8, color, false);
    for (int i = 0; i < 3; i++) {
      int x = cx - 12 + i * 12;
      canvas.drawLine(x + 3, cy + 8, x - 2, cy + 22, 3, color);
    }
  }
}
