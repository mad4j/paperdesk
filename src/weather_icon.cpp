// Icone della previsione meteo in stile outline. Ogni icona e' una scena di forme
// (cerchi, segmenti, poligoni) descritte da distanze; ogni pixel viene campionato al
// centro e il tratto e' sfumato sui livelli di grigio (antialiasing), cosi' i contorni
// restano morbidi anche su un pannello e-ink a 16 grigi.
// Le coordinate delle scene sono in "unita'" (ICON_K pixel ciascuna); ogni scena trasla
// il proprio box di ingombro sull'origine, cosi' che l'icona sia centrata sul punto
// (cx, cy) richiesto. Il codice meteo e' quello WMO restituito da Open-Meteo.

#include "weather.h"
#include "display.h"

constexpr float ICON_K = 1.1f;     // pixel per unita'
constexpr float STROKE_HW = 1.6f;  // meta' dello spessore del tratto, in pixel
constexpr int ICON_R = 46;         // semi-lato dell'area campionata, in pixel
constexpr float CLOUD_GAP = 3.5f;  // margine (unita') con cui una nuvola nasconde cio' che sta dietro

static float circleSd(float x, float y, float cx, float cy, float r) {
  return hypotf(x - cx, y - cy) - r;
}

static float boxSd(float x, float y, float cx, float cy, float hx, float hy) {
  float dx = fabsf(x - cx) - hx, dy = fabsf(y - cy) - hy;
  return hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0);
}

static float segDist(float x, float y, float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay;
  float t = fminf(fmaxf(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0), 1);
  return hypotf(x - ax - t * dx, y - ay - t * dy);
}

// Copertura di un tratto il cui centro dista `d` (unita') dal punto.
static float strokeCov(float d) {
  return fminf(fmaxf(0.5f + STROKE_HW - fabsf(d) * ICON_K, 0), 1);
}

// Copertura dell'area dei punti con distanza con segno < `margin` (unita').
static float areaCov(float d, float margin) {
  return fminf(fmaxf(0.5f + (margin - d) * ICON_K, 0), 1);
}

// Nuvola di scala `sc` con origine in (ox, oy): larga 58, alta 36 (a scala 1), da -22 a +14.
static float cloudSd(float x, float y, float ox, float oy, float sc) {
  x = (x - ox) / sc;
  y = (y - oy) / sc;
  float d = circleSd(x, y, -19, 4, 10);
  d = fminf(d, circleSd(x, y, -2, -6, 16));
  d = fminf(d, circleSd(x, y, 18, 3, 11));
  d = fminf(d, boxSd(x, y, -0.5f, 8.5f, 18.5f, 5.5f));
  return d * sc;
}

// Contorno della nuvola: ogni forma contribuisce con il proprio bordo, tranne dove e'
// dentro un'altra forma (altrimenti nelle concavita' resterebbero tratti interni).
static float cloudStroke(float x, float y, float ox, float oy, float sc) {
  x = (x - ox) / sc;
  y = (y - oy) / sc;
  const float d[4] = {circleSd(x, y, -19, 4, 10) * sc, circleSd(x, y, -2, -6, 16) * sc,
                      circleSd(x, y, 18, 3, 11) * sc, boxSd(x, y, -0.5f, 8.5f, 18.5f, 5.5f) * sc};
  float cov = 0;
  for (int i = 0; i < 4; i++) {
    float visible = 1;
    for (int j = 0; j < 4; j++) {
      if (j != i) visible = fminf(visible, fminf(fmaxf(0.85f + d[j] * ICON_K, 0), 1));
    }
    cov = fmaxf(cov, strokeCov(d[i]) * visible);
  }
  return cov;
}

// Sole: cerchio con 8 raggi.
static float sunCov(float x, float y, float cx, float cy, float r, float rayIn, float rayOut) {
  x -= cx;
  y -= cy;
  float cov = strokeCov(hypotf(x, y) - r);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4, c = cosf(a), s = sinf(a);
    cov = fmaxf(cov, strokeCov(segDist(x, y, c * rayIn, s * rayIn, c * rayOut, s * rayOut)));
  }
  return cov;
}

static float lineCov(float x, float y, float ax, float ay, float bx, float by) {
  return strokeCov(segDist(x, y, ax, ay, bx, by));
}

static float boltCov(float x, float y, float ox, float oy) {
  static const float P[7][2] = {{3, 0}, {-6, 13}, {-1, 13}, {-5, 26}, {8, 9}, {2, 9}, {8, 0}};
  float d = 1e9f;
  for (int i = 0; i < 7; i++) {
    const float *a = P[i], *b = P[(i + 1) % 7];
    d = fminf(d, segDist(x - ox, y - oy, a[0], a[1], b[0], b[1]));
  }
  return strokeCov(d);
}

static float snowflakeCov(float x, float y, float cx, float cy) {
  x -= cx;
  y -= cy;
  float cov = 0;
  for (int i = 0; i < 3; i++) {
    float a = i * PI / 3, c = cosf(a) * 5, s = sinf(a) * 5;
    cov = fmaxf(cov, lineCov(x, y, -c, -s, c, s));
  }
  return cov;
}

enum IconKind { SUN, PARTLY, OVERCAST, FOG, SNOW, THUNDER, RAIN };

static IconKind kindOf(int code) {
  if (code <= 1) return SUN;
  if (code == 2) return PARTLY;
  if (code == 3) return OVERCAST;
  if (code == 45 || code == 48) return FOG;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SNOW;
  if (code >= 95) return THUNDER;
  return RAIN;  // pioggerella, pioggia, rovesci
}

// Copertura (0-1) dell'icona nel punto (x, y), relativo al centro dell'icona.
static float iconCov(IconKind kind, float x, float y) {
  switch (kind) {
    case SUN:
      return sunCov(x, y, 0, 0, 15, 22, 30);
    case PARTLY: {  // sole dietro una nuvola
      x += 2.5f;
      y += -4;
      float sun = sunCov(x, y, -12, -12, 10, 14, 20);
      float cd = cloudSd(x, y, 8, 10, 1);
      return fmaxf(sun * (1 - areaCov(cd, CLOUD_GAP)), cloudStroke(x, y, 8, 10, 1));
    }
    case OVERCAST: {  // due nuvole sovrapposte
      x += 0.5f;
      y += -2.75f;
      float front = cloudSd(x, y, -4, 8, 1);
      float back = cloudStroke(x, y, 13, -12, 0.72f) * (1 - areaCov(front, CLOUD_GAP));
      return fmaxf(back, cloudStroke(x, y, -4, 8, 1));
    }
    case FOG: {
      float cov = 0;
      for (int i = 0; i < 4; i++) {
        float hl = i % 2 ? 20 : 28, ly = -21 + i * 14;
        cov = fmaxf(cov, lineCov(x, y, -hl, ly, hl, ly));
      }
      return cov;
    }
    case SNOW: {
      y += -0.9f;
      float cov = cloudStroke(x, y, 0, -9, 1);
      cov = fmaxf(cov, snowflakeCov(x, y, -16, 16));
      cov = fmaxf(cov, snowflakeCov(x, y, 0, 25));
      return fmaxf(cov, snowflakeCov(x, y, 16, 16));
    }
    case THUNDER: {
      y += -1.1f;
      return fmaxf(cloudStroke(x, y, 0, -12, 1), boltCov(x, y, -1, 6));
    }
    default: {  // RAIN
      y += -1.6f;
      float cov = cloudStroke(x, y, 0, -9, 1);
      for (int i = 0; i < 3; i++) {
        float dx = -16 + i * 16;
        cov = fmaxf(cov, lineCov(x, y, dx + 4, 12, dx - 3, 27));
      }
      return cov;
    }
  }
}

void drawWeatherIcon(int cx, int cy, int code, uint8_t color) {
  if (code < 0) {
    drawText("--", cx, cy, MC_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
    return;
  }

  const IconKind kind = kindOf(code);
  for (int py = -ICON_R; py < ICON_R; py++) {
    for (int px = -ICON_R; px < ICON_R; px++) {
      float cov = iconCov(kind, (px + 0.5f) / ICON_K, (py + 0.5f) / ICON_K);
      if (cov < 0.04f) continue;
      canvas.drawPixel(cx + px, cy + py, C_PANEL + lroundf((color - C_PANEL) * cov));
    }
  }
}
