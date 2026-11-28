// Icone della previsione meteo, disegnate con primitive (stile pieno, come le altre
// icone del pannello). Il codice e' quello WMO restituito da Open-Meteo.
// Le coordinate sono espresse per un'icona di ~48 px e moltiplicate per ICON_SCALE.

#include "weather.h"
#include "display.h"

constexpr int ICON_SCALE = 170;  // percentuale: 100 = ~48 px, 170 = ~82 px

static int s(int v) { return (v * ICON_SCALE + (v < 0 ? -50 : 50)) / 100; }
static int thick() { return max(3, s(3)); }

// Nuvola larga ~40 (a scala 100) che si estende da cy-16 a cy+11; `g` la ingrossa di
// g pixel (serve per il contorno chiaro che la stacca da cio' che sta dietro).
static void cloudShape(int cx, int cy, int g, uint8_t color) {
  canvas.fillCircle(cx + s(-12), cy + s(3), s(8) + g, color);
  canvas.fillCircle(cx + s(-1), cy + s(-4), s(12) + g, color);
  canvas.fillCircle(cx + s(11), cy + s(2), s(9) + g, color);
  canvas.fillRect(cx + s(-12), cy + s(2) - g, s(24), s(10) + 2 * g, color);
}

static void drawCloud(int cx, int cy, uint8_t color, bool outline) {
  if (outline) cloudShape(cx, cy, max(3, s(3)), C_PANEL);
  cloudShape(cx, cy, 0, color);
}

static void drawSun(int cx, int cy, int r, uint8_t color) {
  r = s(r);
  canvas.fillCircle(cx, cy, r, color);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    float c = cosf(a), sn = sinf(a);
    canvas.drawLine(cx + lroundf(c * (r + s(5))), cy + lroundf(sn * (r + s(5))),
                    cx + lroundf(c * (r + s(11))), cy + lroundf(sn * (r + s(11))), thick(), color);
  }
}

static void drawBoltIcon(int x, int y, uint8_t color) {  // 11x22 (a scala 100), origine in alto a sinistra
  canvas.fillTriangle(x + s(8), y, x + s(1), y + s(12), x + s(6), y + s(12), color);
  canvas.fillTriangle(x + s(5), y + s(9), x + s(11), y + s(9), x + s(3), y + s(22), color);
}

void drawWeatherIcon(int cx, int cy, int code, uint8_t color) {
  if (code < 0) {
    drawText("--", cx, cy, MC_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
    return;
  }

  if (code <= 1) {  // sereno / prevalentemente sereno
    drawSun(cx, cy, 11, color);
  } else if (code == 2) {  // parzialmente nuvoloso: sole dietro una nuvola
    drawSun(cx + s(-9), cy + s(-9), 8, color);
    drawCloud(cx + s(4), cy + s(4), color, true);
  } else if (code == 3) {  // coperto
    drawCloud(cx, cy + s(-2), color, false);
  } else if (code == 45 || code == 48) {  // nebbia
    for (int i = 0; i < 4; i++) {
      int w = s(i % 2 ? 30 : 40);
      canvas.fillRoundRect(cx - w / 2, cy + s(-15 + i * 10), w, max(5, s(5)), max(2, s(2)), color);
    }
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {  // neve
    drawCloud(cx, cy + s(-8), color, false);
    for (int i = 0; i < 3; i++) {
      canvas.fillCircle(cx + s(-12 + i * 12), cy + s(12 + (i % 2) * 6), max(3, s(3)), color);
    }
  } else if (code >= 95) {  // temporale
    drawCloud(cx, cy + s(-8), color, false);
    drawBoltIcon(cx + s(-5), cy + s(5), color);
  } else {  // pioggerella, pioggia, rovesci
    drawCloud(cx, cy + s(-8), color, false);
    for (int i = 0; i < 3; i++) {
      int x = cx + s(-12 + i * 12);
      canvas.drawLine(x + s(3), cy + s(8), x + s(-2), cy + s(22), thick(), color);
    }
  }
}
