// Pagina "Arte": una composizione di arte generativa a tutto schermo, senza barra in alto.
// Ogni volta che si apre la pagina, e ogni ART_REFRESH_MIN minuti, si sceglie il successivo
// di sedici algoritmi (in ordine casuale), con un seme casuale; seme e algoritmo restano in memoria RTC, cosi'
// ogni altro ridisegno produce esattamente la stessa immagine. Linee, cerchi e bordi si
// disegnano con antialiasing (sfumando tra i 16 grigi del pannello).

#include "ui.h"
#include <math.h>
#include "display.h"

// Zona del disegno: tutto lo schermo.
static constexpr int AX = 0, AY = 0, AW = W, AH = H;

enum Algo {
  ALGO_FLOW,
  ALGO_CIRCLES,
  ALGO_TRUCHET,
  ALGO_MONDRIAN,
  ALGO_SPIRO,
  ALGO_CONTOUR,
  ALGO_VORONOI,
  ALGO_WAVES,
  ALGO_JULIA,
  ALGO_AUTOMATON,
  ALGO_PHYLLO,
  ALGO_TREE,
  ALGO_HARMONO,
  ALGO_RIDGES,
  ALGO_ATTRACTOR,
  ALGO_HALFTONE,
  ALGO_COUNT
};

static RTC_DATA_ATTR uint32_t artSeed = 1;
static RTC_DATA_ATTR int artAlgo = ALGO_COUNT - 1;
static RTC_DATA_ATTR uint8_t artDeck[ALGO_COUNT];
static RTC_DATA_ATTR int artDeckPos = ALGO_COUNT;  // mazzo esaurito: al primo avvio si rimescola

// Con `inverted` l'immagine e' in negativo (sfondo scuro).
static bool inverted = false;

static uint8_t G(int level) {
  if (level < 0) level = 0;
  if (level > 15) level = 15;
  return inverted ? 15 - level : level;
}

// ---------- numeri casuali e rumore, deterministici a partire dal seme ----------

static uint32_t rngState = 1;

static uint32_t rnd32() {
  rngState ^= rngState << 13;
  rngState ^= rngState >> 17;
  rngState ^= rngState << 5;
  return rngState;
}

static int rnd(int n) { return (int)(rnd32() % (uint32_t)n); }
static int rndRange(int a, int b) { return a + rnd(b - a + 1); }
static float rndf() { return (rnd32() >> 8) * (1.0f / 16777216.0f); }

static uint32_t noiseSeed = 0;

static float lattice(int x, int y) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + noiseSeed;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return (h & 0xFFFF) / 65535.0f;
}

// Rumore di valore con interpolazione morbida, in [0, 1].
static float vnoise(float x, float y) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = x - xi, fy = y - yi;
  fx = fx * fx * (3 - 2 * fx);
  fy = fy * fy * (3 - 2 * fy);
  float top = lattice(xi, yi), bottom = lattice(xi, yi + 1);
  top += (lattice(xi + 1, yi) - top) * fx;
  bottom += (lattice(xi + 1, yi + 1) - bottom) * fx;
  return top + (bottom - top) * fy;
}

// Tre ottave, normalizzate in [0, 1].
static float fbm(float x, float y) {
  return (vnoise(x, y) + 0.5f * vnoise(x * 2, y * 2) + 0.25f * vnoise(x * 4, y * 4)) / 1.75f;
}

static bool inArt(int x, int y) { return x >= AX && x < AX + AW && y >= AY && y < AY + AH; }

// ---------- primitive con antialiasing ----------
// Il canvas ha 16 grigi: la copertura frazionaria di un pixel si ottiene mescolando il
// grigio da disegnare con quello gia' presente. Le coordinate sono in virgola mobile,
// con il centro del pixel (x, y) in coordinate intere.

static void blendPixel(int x, int y, float cov, uint8_t c) {
  if (cov <= 0.02f || !inArt(x, y)) return;
  if (cov >= 0.98f) {
    canvas.drawPixel(x, y, c);
    return;
  }
  int old = canvas.readPixel(x, y);
  canvas.drawPixel(x, y, (int)(old + (c - old) * cov + 0.5f));
}

// Corona circolare tra rIn e rOut (rIn <= 0: disco pieno).
static void aaAnnulus(float cx, float cy, float rIn, float rOut, uint8_t c) {
  const float ro = rOut + 0.5f, ri = rIn - 0.5f;
  const int y0 = (int)floorf(cy - ro), y1 = (int)ceilf(cy + ro);
  for (int y = y0; y <= y1; y++) {
    if (y < AY || y >= AY + AH) continue;
    float dy = y - cy;
    float o2 = ro * ro - dy * dy;
    if (o2 <= 0) continue;
    float xo = sqrtf(o2);
    float xi = (ri > 0 && ri * ri > dy * dy) ? sqrtf(ri * ri - dy * dy) : 0;  // buco interno
    const int xb = (int)ceilf(cx + xo);
    for (int x = (int)floorf(cx - xo); x <= xb; x++) {
      float dx = x - cx;
      if (fabsf(dx) < xi) {
        x = (int)ceilf(cx + xi) - 1;
        continue;
      }
      float d = sqrtf(dx * dx + dy * dy);
      float cov = fminf(rOut + 0.5f - d, d - rIn + 0.5f);
      blendPixel(x, y, cov > 1 ? 1 : cov, c);
    }
  }
}

static void aaDisk(float cx, float cy, float r, uint8_t c) { aaAnnulus(cx, cy, -1, r, c); }

static void aaRing(float cx, float cy, float r, float w, uint8_t c) {
  aaAnnulus(cx, cy, r - w * 0.5f, r + w * 0.5f, c);
}

// Segmento di spessore `w`. Con `cap` falso l'ultimo punto e' escluso, cosi' le spezzate
// fatte di segmenti consecutivi non sovrappongono (e non scuriscono) i giunti.
static void aaLine(float x0, float y0, float x1, float y1, uint8_t c, float w = 1.0f,
                   bool cap = true) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = sqrtf(dx * dx + dy * dy);
  if (len < 1e-3f) {
    if (cap) aaDisk(x0, y0, w * 0.5f, c);
    return;
  }
  const bool steep = fabsf(dy) > fabsf(dx);
  float t;
  if (steep) {
    t = x0; x0 = y0; y0 = t;
    t = x1; x1 = y1; y1 = t;
  }
  if (x0 > x1) {
    t = x0; x0 = x1; x1 = t;
    t = y0; y0 = y1; y1 = t;
  }
  const float slope = (y1 - y0) / (x1 - x0), cosT = (x1 - x0) / len;
  const float hw = w * 0.5f + 0.5f;  // semispessore piu' mezzo pixel di sfumatura
  for (int m = (int)ceilf(x0); cap ? m <= x1 : m < x1; m++) {
    float center = y0 + (m - x0) * slope;
    const int jb = (int)ceilf(center + hw);
    for (int j = (int)floorf(center - hw); j <= jb; j++) {
      float cov = hw - fabsf(j - center) * cosT;
      if (steep) {
        blendPixel(j, m, cov > 1 ? 1 : cov, c);
      } else {
        blendPixel(m, j, cov > 1 ? 1 : cov, c);
      }
    }
  }
}

// Grigio di un pixel in un campo a bande: u e' il valore continuo (la banda n copre
// [n, n+1)), g il suo gradiente in unita' per pixel; la banda n ha grigio n * step.
// Sul confine tra due bande il grigio sfuma su un pixel.
static float bandGray(float u, float g, int bands, float step) {
  int n = (int)floorf(u);
  float f = u - n;
  float v = (n < 0 ? 0 : (n >= bands ? bands - 1 : n)) * step;
  if (g < 1e-6f) return v;
  if (n >= 1 && n <= bands - 1 && f < 0.5f * g) v += ((n - 1) * step - v) * (0.5f - f / g);
  if (n >= 0 && n <= bands - 2 && 1 - f < 0.5f * g) v += ((n + 1) * step - v) * (0.5f - (1 - f) / g);
  return v;
}

static void putGray(int x, int y, float v) { canvas.drawPixel(x, y, (int)(v + 0.5f)); }

// ---------- algoritmi ----------

// Particelle che seguono le linee di un campo vettoriale ricavato dal rumore.
static void drawFlow() {
  const float scale = 0.0045f;
  const float off = rndf() * 100;
  for (int i = 0; i < 750; i++) {
    float x = AX + rnd(AW), y = AY + rnd(AH);
    uint8_t c = G(rndRange(3, 14));
    for (int s = 0; s < 130; s++) {
      float a = fbm(x * scale + off, y * scale + off) * 4 * (float)PI * 1.3f;
      float nx = x + cosf(a) * 2.5f, ny = y + sinf(a) * 2.5f;
      if (!inArt((int)nx, (int)ny)) break;
      aaLine(x, y, nx, ny, c, 1.0f, false);
      x = nx;
      y = ny;
    }
  }
}

// Cerchi di raggio decrescente che non si sovrappongono (impacchettamento casuale).
static void drawCircles() {
  struct Circle {
    int16_t x, y, r;
  };
  static Circle cs[320];
  int n = 0, maxR = 80;
  for (int attempt = 0; attempt < 6000 && n < 320; attempt++) {
    if (attempt % 600 == 599 && maxR > 16) maxR -= 8;
    int r = rndRange(6, maxR);
    int x = AX + r + 3 + rnd(AW - 2 * r - 6);
    int y = AY + r + 3 + rnd(AH - 2 * r - 6);
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
      int dx = x - cs[i].x, dy = y - cs[i].y, m = r + cs[i].r + 3;
      ok = dx * dx + dy * dy >= m * m;
    }
    if (!ok) continue;
    cs[n++] = {(int16_t)x, (int16_t)y, (int16_t)r};
    aaDisk(x, y, r, G(rndRange(2, 13)));
    aaRing(x, y, r, 1.5f, G(15));
    if (r > 20 && rnd(2)) {  // anelli concentrici
      for (int k = r - 6; k > 4; k -= 6) aaRing(x, y, k, 1.5f, G(k % 12 < 6 ? 0 : 15));
    } else {
      aaDisk(x, y, r / 4.0f, G(15));
    }
  }
}

// Arco di cerchio come spezzata, con spessore di 2 pixel.
static void arc(float cx, float cy, float r, float a0, float a1, uint8_t c) {
  const int steps = 16;
  float px = cx + r * cosf(a0), py = cy + r * sinf(a0);
  for (int i = 1; i <= steps; i++) {
    float a = a0 + (a1 - a0) * i / steps;
    float x = cx + r * cosf(a), y = cy + r * sinf(a);
    aaLine(px, py, x, y, c, 2.0f, i == steps);
    px = x;
    py = y;
  }
}

// Piastrelle di Truchet: in ogni quadrato due archi, in una delle due orientazioni.
static void drawTruchet() {
  const int t = 41, cols = AW / t, rows = AH / t;
  const int ox = AX + (AW - cols * t) / 2, oy = AY + (AH - rows * t) / 2;
  const float h = (float)PI / 2;
  for (int row = 0; row < rows; row++) {
    for (int col = 0; col < cols; col++) {
      int x = ox + col * t, y = oy + row * t;
      if (rnd(5) == 0) canvas.fillRect(x, y, t, t, G(2));
      bool flip = rnd(2);
      // angoli della piastrella, nell'ordine: in alto a sinistra, in alto a destra,
      // in basso a destra, in basso a sinistra; ognuno copre il proprio quarto di giro
      const int cxs[4] = {x, x + t, x + t, x};
      const int cys[4] = {y, y, y + t, y + t};
      for (int k = flip ? 1 : 0; k < 4; k += 2) {
        for (int d = -1; d <= 1; d++) {
          arc(cxs[k], cys[k], t * 0.5f + d * 6, k * h, (k + 1) * h, G(d == 0 ? 15 : 8));
        }
      }
    }
  }
}

static void mondrianCell(int x, int y, int w, int h, int depth) {
  const int minSize = 50;
  bool canSplitV = w >= 2 * minSize, canSplitH = h >= 2 * minSize;
  if ((!canSplitV && !canSplitH) || (depth > 2 && rnd(100) < 12 + depth * 7)) {
    static const uint8_t tones[] = {0, 0, 0, 0, 3, 6, 9, 12, 15};
    canvas.fillRect(x, y, w, h, G(tones[rnd(sizeof(tones))]));
    canvas.fillRect(x, y, w, 2, G(15));
    canvas.fillRect(x, y + h - 2, w, 2, G(15));
    canvas.fillRect(x, y, 2, h, G(15));
    canvas.fillRect(x + w - 2, y, 2, h, G(15));
    return;
  }
  bool vertical = canSplitV && (!canSplitH || (w > h ? rnd(100) < 70 : rnd(100) < 30));
  if (vertical) {
    int s = rndRange(minSize, w - minSize);
    mondrianCell(x, y, s, h, depth + 1);
    mondrianCell(x + s, y, w - s, h, depth + 1);
  } else {
    int s = rndRange(minSize, h - minSize);
    mondrianCell(x, y, w, s, depth + 1);
    mondrianCell(x, y + s, w, h - s, depth + 1);
  }
}

static int gcdInt(int a, int b) { return b == 0 ? a : gcdInt(b, a % b); }

// Ipotrocoidi (le curve dello Spirografo) concentriche.
static void drawSpiro() {
  const int cx = AX + AW / 2, cy = AY + AH / 2;
  const float scales[3] = {1.0f, 0.6f, 0.3f};
  const uint8_t tones[3] = {15, 10, 6};
  for (int k = 0; k < 3; k++) {
    int R, r, g;
    do {
      R = rndRange(40, 120);
      r = rndRange(7, R - 1);
      g = gcdInt(R, r);
    } while (r / g > 45 || r / g < 3);
    float d = r * (0.55f + rndf() * 0.7f);
    float extent = (R - r) + d;
    float s = (AH / 2 - 10) * scales[k] / extent;
    float turns = (float)r / g;  // giri necessari a chiudere la curva
    float k1 = (float)(R - r) / r;
    float end = 2 * (float)PI * turns, dt = 0.05f;
    float rot = rndf() * 2 * (float)PI;
    float px = 0, py = 0;
    for (float t = 0; t <= end + dt; t += dt) {
      float x = (R - r) * cosf(t) + d * cosf(k1 * t);
      float y = (R - r) * sinf(t) - d * sinf(k1 * t);
      float sx = cx + s * (x * cosf(rot) - y * sinf(rot));
      float sy = cy + s * (x * sinf(rot) + y * cosf(rot));
      if (t > 0) aaLine(px, py, sx, sy, G(tones[k]), 1.0f, false);
      px = sx;
      py = sy;
    }
  }
}

// Curve di livello di un paesaggio di rumore: a bande di grigio, con le isoipse in nero.
// Il rumore si calcola ogni B pixel e si interpola; le isoipse sfumano in base alla
// distanza dal confine tra due livelli.
static void drawContour() {
  const int B = 3, bw = AW / B, bh = AH / B;
  const float scale = 0.006f * B;
  const float ox = rndf() * 100, oy = rndf() * 100;
  static float rows[2][AW / B + 2];
  auto field = [&](int bx, int by) { return (fbm(bx * scale + ox, by * scale + oy) - 0.2f) / 0.6f * 12; };
  for (int bx = 0; bx <= bw; bx++) rows[0][bx] = field(bx, 0);
  for (int by = 0; by < bh; by++) {
    const float* cur = rows[by & 1];
    float* next = rows[(by + 1) & 1];
    for (int bx = 0; bx <= bw; bx++) next[bx] = field(bx, by + 1);
    for (int bx = 0; bx < bw; bx++) {
      const float v00 = cur[bx], v10 = cur[bx + 1], v01 = next[bx], v11 = next[bx + 1];
      for (int iy = 0; iy < B; iy++) {
        const float fy = (float)iy / B;
        const float gx = ((v10 - v00) * (1 - fy) + (v11 - v01) * fy) / B;
        for (int ix = 0; ix < B; ix++) {
          const float fx = (float)ix / B;
          const float gy = ((v01 - v00) * (1 - fx) + (v11 - v10) * fx) / B;
          const float u = v00 + (v10 - v00) * fx + (v01 - v00) * fy + (v00 - v10 - v01 + v11) * fx * fy;
          const int n = (int)floorf(u);
          const float f = u - n;
          const int level = (n < 0 ? 0 : (n > 11 ? 11 : n)) * 3 / 4;
          const float base = G(level);
          float df = 1e9f;  // distanza (in unita' di u) dal confine piu' vicino
          if (n >= 1 && n <= 11) df = f;
          if (n >= 0 && n <= 10 && 1 - f < df) df = 1 - f;
          float v = base;
          const float g2 = gx * gx + gy * gy;
          if (df * df < 2.89f * g2) {  // linea di 2.4 px: semispessore 1.2 + 0.5 di sfumatura
            float cov = 1.7f - df / sqrtf(g2);
            v += (G(15) - base) * (cov > 1 ? 1 : cov);
          }
          putGray(AX + bx * B + ix, AY + by * B + iy, v);
        }
      }
    }
  }
}

// Diagramma di Voronoi: cella = zona piu' vicina a un punto, con i bordi in nero.
// Lontano dai bordi si riempiono blocchi di B pixel; vicino ai bordi si calcola ogni
// pixel, con la copertura della linea secondo la distanza dal confine tra due celle.
static void drawVoronoi() {
  const int N = 36, B = 3;
  int px[N], py[N];
  uint8_t tone[N];
  for (int i = 0; i < N; i++) {
    px[i] = AX + rnd(AW);
    py[i] = AY + rnd(AH);
    tone[i] = G(rndRange(1, 11));
  }
  // Restituisce (distanza dal secondo punto piu' vicino) - (distanza dal piu' vicino).
  auto nearest = [&](int x, int y, int& best) {
    best = 0;
    int32_t d1 = INT32_MAX, d2 = INT32_MAX;
    for (int i = 0; i < N; i++) {
      int32_t dx = x - px[i], dy = y - py[i], d = dx * dx + dy * dy;
      if (d < d1) {
        d2 = d1;
        d1 = d;
        best = i;
      } else if (d < d2) {
        d2 = d;
      }
    }
    return sqrtf((float)d2) - sqrtf((float)d1);
  };
  for (int by = 0; by < AH / B; by++) {
    for (int bx = 0; bx < AW / B; bx++) {
      int x0 = AX + bx * B, y0 = AY + by * B, best;
      // 8 > 2.5 (bordo) + 2 * mezza diagonale del blocco: nessun pixel puo' toccare il bordo
      if (nearest(x0 + B / 2, y0 + B / 2, best) > 8.0f) {
        canvas.fillRect(x0, y0, B, B, tone[best]);
        continue;
      }
      for (int y = y0; y < y0 + B; y++) {
        for (int x = x0; x < x0 + B; x++) {
          float diff = nearest(x, y, best);
          float cov = 1.75f - diff * 0.5f;  // la distanza dal bordo e' circa diff / 2
          putGray(x, y, tone[best] + (G(15) - tone[best]) * (cov > 1 ? 1 : (cov < 0 ? 0 : cov)));
        }
      }
    }
  }
  for (int i = 0; i < N; i++) aaDisk(px[i], py[i], 4, G(15));
}

// Interferenza di onde circolari emesse da alcune sorgenti, a bande di grigio. Il campo si
// calcola ogni B pixel e si interpola; i confini tra le bande sfumano su un pixel.
static void drawWaves() {
  const int N = 4, B = 2, gw = AW / B, gh = AH / B;
  float sx[N], sy[N], k[N], ph[N];
  for (int i = 0; i < N; i++) {
    sx[i] = AX + rnd(AW);
    sy[i] = AY + rnd(AH);
    k[i] = 2 * (float)PI / (float)rndRange(14, 34);
    ph[i] = rndf() * 2 * (float)PI;
  }
  static float rows[2][AW / B + 2];
  auto field = [&](int gx, int gy) {
    float x = AX + gx * B, y = AY + gy * B, sum = 0;
    for (int i = 0; i < N; i++) {
      float dx = x - sx[i], dy = y - sy[i];
      sum += cosf(sqrtf(dx * dx + dy * dy) * k[i] + ph[i]);
    }
    return (sum / N * 0.5f + 0.5f) * 6;  // 6 bande di grigio
  };
  for (int gx = 0; gx <= gw; gx++) rows[0][gx] = field(gx, 0);
  for (int gy = 0; gy < gh; gy++) {
    const float* cur = rows[gy & 1];
    float* next = rows[(gy + 1) & 1];
    for (int gx = 0; gx <= gw; gx++) next[gx] = field(gx, gy + 1);
    for (int gx = 0; gx < gw; gx++) {
      const float v00 = cur[gx], v10 = cur[gx + 1], v01 = next[gx], v11 = next[gx + 1];
      for (int iy = 0; iy < B; iy++) {
        const float fy = (float)iy / B;
        const float dxv = ((v10 - v00) * (1 - fy) + (v11 - v01) * fy) / B;
        for (int ix = 0; ix < B; ix++) {
          const float fx = (float)ix / B;
          const float dyv = ((v01 - v00) * (1 - fx) + (v11 - v10) * fx) / B;
          const float u = v00 + (v10 - v00) * fx + (v01 - v00) * fy + (v00 - v10 - v01 + v11) * fx * fy;
          float v = bandGray(u, sqrtf(dxv * dxv + dyv * dyv), 6, 3.0f);
          putGray(AX + gx * B + ix, AY + gy * B + iy, G((int)(v + 0.5f)));
        }
      }
    }
  }
}

// ---------- altri algoritmi ----------

// Insieme di Julia: per ogni punto si conta dopo quante iterazioni z -> z^2 + c "scappa";
// il conteggio e' reso continuo (smooth coloring) e il grigio ne segue un'onda triangolare,
// cosi' non ci sono scalini tra una banda e l'altra.
static void drawJulia() {
  static const float C[][2] = {{-0.8f, 0.156f},     {-0.4f, 0.6f},      {0.285f, 0.01f},
                               {-0.70176f, -0.3842f}, {-0.835f, -0.2321f}, {0.355f, 0.355f},
                               {-0.123f, 0.745f}};
  const int k = rnd(sizeof(C) / sizeof(C[0]));
  const float cr = C[k][0] + (rndf() - 0.5f) * 0.02f, ci = C[k][1] + (rndf() - 0.5f) * 0.02f;
  const float half = 1.7f / (1.0f + rndf() * 1.2f);  // mezza larghezza della finestra
  const int maxIt = 40;
  const float step = half / (AW / 2);
  for (int by = 0; by < AH; by++) {
    const float y0 = (by + 0.5f - AH / 2) * step;
    for (int bx = 0; bx < AW; bx++) {
      float zr = (bx + 0.5f - AW / 2) * step, zi = y0;
      float m2 = zr * zr + zi * zi;
      int i = 0;
      while (i < maxIt && m2 < 256) {
        float t = zr * zr - zi * zi + cr;
        zi = 2 * zr * zi + ci;
        zr = t;
        m2 = zr * zr + zi * zi;
        i++;
      }
      if (i == maxIt) {
        canvas.drawPixel(AX + bx, AY + by, G(15));
        continue;
      }
      float mu = i + 1 - log2f(log2f(m2) * 0.5f);  // iterazioni "frazionarie"
      float f = mu * 0.125f;
      f -= floorf(f);
      float tri = f < 0.5f ? f * 2 : 2 - f * 2;
      canvas.drawPixel(AX + bx, AY + by, G((int)(tri * 14 + 0.5f)));
    }
  }
}

// Automa cellulare elementare (regole di Wolfram): ogni riga deriva dalla precedente.
static void drawAutomaton() {
  static const uint8_t rules[] = {30, 90, 110, 18, 22, 126, 150, 45};
  const uint8_t rule = rules[rnd(sizeof(rules))];
  const int cell = 4, cols = AW / cell, rows = AH / cell;
  static uint8_t cur[AW / 4], next[AW / 4];
  const bool single = rule != 110 && rnd(3) != 0;  // un solo punto, oppure partenza casuale
  for (int i = 0; i < cols; i++) cur[i] = single ? (i == cols / 2) : (rnd(3) == 0);
  for (int r = 0; r < rows; r++) {
    for (int i = 0; i < cols; i++) {
      if (cur[i]) canvas.fillRect(AX + i * cell, AY + r * cell, cell - 1, cell - 1, G(15));
      int l = cur[(i + cols - 1) % cols], c = cur[i], rt = cur[(i + 1) % cols];
      next[i] = (rule >> (l << 2 | c << 1 | rt)) & 1;
    }
    memcpy(cur, next, cols);
  }
}

// Fillotassi: i punti si dispongono a spirale, ognuno ruotato dell'angolo aureo.
static void drawPhyllotaxis() {
  const float angle = 2.39996323f + (rndf() - 0.5f) * 0.004f;
  const float c = 7.5f + rndf() * 3;
  const int cx = AX + AW / 2, cy = AY + AH / 2;
  for (int n = 1; n < 5200; n++) {
    float r = c * sqrtf((float)n), a = n * angle;
    float x = cx + r * cosf(a), y = cy + r * sinf(a);
    float rad = 1 + r * 0.011f;
    if (x < -rad || x > AX + AW + rad || y < -rad || y > AY + AH + rad) continue;
    aaDisk(x, y, rad, G(n % 3 == 0 ? 15 : (n % 3 == 1 ? 9 : 4)));
  }
}

// Albero frattale: ogni ramo ne genera due, piu' corti e inclinati in modo casuale.
static void branch(float x, float y, float ang, float len, int depth, float spread,
                   float shrink) {
  float x2 = x + cosf(ang) * len, y2 = y + sinf(ang) * len;
  float w = 0.9f + depth * 0.35f;
  aaLine(x, y, x2, y2, G(15), w);
  aaDisk(x2, y2, w * 0.5f, G(15));  // giunto arrotondato
  if (depth == 0) {
    aaDisk(x2, y2, 3, G(9));
    return;
  }
  for (int s = -1; s <= 1; s += 2) {
    float a = ang + s * spread * (0.7f + rndf() * 0.6f);
    branch(x2, y2, a, len * shrink * (0.85f + rndf() * 0.3f), depth - 1, spread, shrink);
  }
}

static void drawTree() {
  aaDisk(AX + rnd(AW), AY + 60 + rnd(100), rndRange(40, 70), G(3));
  branch(AX + AW / 2, AY + AH, -(float)PI / 2, AH * 0.2f, 9, 0.35f + rndf() * 0.3f,
         0.72f + rndf() * 0.06f);
}

// Armonografo: due pendoli smorzati per asse; la traccia si avvolge su se stessa.
static void drawHarmonograph() {
  float f[4], p[4], d[4];
  for (int i = 0; i < 4; i++) {
    f[i] = (float)rndRange(2, 5) + (rndf() - 0.5f) * 0.012f;
    p[i] = rndf() * 2 * (float)PI;
    d[i] = 0.004f + rndf() * 0.006f;
  }
  const float ax = AW * 0.23f, ay = AH * 0.23f;
  float px = 0, py = 0;
  for (int s = 0; s < 14000; s++) {
    float t = s * 0.02f;
    float x = ax * (sinf(f[0] * t + p[0]) * expf(-d[0] * t) + sinf(f[1] * t + p[1]) * expf(-d[1] * t));
    float y = ay * (sinf(f[2] * t + p[2]) * expf(-d[2] * t) + sinf(f[3] * t + p[3]) * expf(-d[3] * t));
    float sx = AX + AW / 2 + x, sy = AY + AH / 2 + y;
    if (s > 0) aaLine(px, py, sx, sy, G(15), 1.0f, false);
    px = sx;
    py = sy;
  }
}

// Righe di rilievi sovrapposte (come la copertina di "Unknown Pleasures"): le righe
// davanti coprono quelle dietro.
static void drawRidges() {
  const int rows = 44, step = 3, pts = AW / step + 1;
  const float ox = rndf() * 100, width = AW * (0.18f + rndf() * 0.12f);
  static float ys[AW / 3 + 2];
  for (int r = 0; r < rows; r++) {
    int base = AY + 80 + r * 10;
    for (int i = 0; i < pts; i++) {
      int x = AX + i * step;
      float dx = (x - AX - AW / 2) / width;
      float h = expf(-dx * dx) * fbm(x * 0.05f + ox, r * 1.7f);
      float y = base - h * h * 190;
      ys[i] = y < AY ? AY : y;
    }
    // si coprono le righe dietro a partire dalla riga di pixel piu' vicina alla linea;
    // la linea sfumata, disegnata dopo, si mescola con il nero sotto e con la riga dietro sopra
    for (int x = AX; x < AX + (pts - 1) * step; x++) {
      float u = (float)(x - AX) / step;
      int i = (int)u;
      float y = ys[i] + (ys[i + 1] - ys[i]) * (u - i);
      int top = (int)(y + 0.5f);
      canvas.fillRect(x, top, 1, AY + AH - top, G(0));
    }
    for (int i = 0; i + 1 < pts; i++) {
      aaLine(AX + i * step, ys[i], AX + (i + 1) * step, ys[i + 1], G(15), 1.0f, i + 2 == pts);
    }
  }
}

// Scurisce di `step` livelli un pixel verso il colore dell'inchiostro.
static void inkPixel(int x, int y, int step) {
  if (step <= 0 || !inArt(x, y)) return;
  int v = canvas.readPixel(x, y) + (inverted ? -step : step);
  canvas.drawPixel(x, y, v < 0 ? 0 : (v > 15 ? 15 : v));
}

// Distribuisce `amount` livelli d'inchiostro sui quattro pixel attorno a (fx, fy), in
// proporzione alla vicinanza; la parte frazionaria si arrotonda a caso (in media esatta).
static void inkSplat(float fx, float fy, float amount) {
  int x = (int)floorf(fx), y = (int)floorf(fy);
  float ax = fx - x, ay = fy - y;
  const float wgt[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
  for (int i = 0; i < 4; i++) {
    float v = amount * wgt[i];
    int n = (int)v;
    if ((rnd32() & 0xFFFF) < (uint32_t)((v - n) * 65536)) n++;
    inkPixel(x + (i & 1), y + (i >> 1), n);
  }
}

// Attrattore di Clifford: l'orbita di una mappa caotica, disegnata come densita' di punti.
static void drawAttractor() {
  static const float P[][4] = {{-1.4f, 1.6f, 1.0f, 0.7f},   {1.7f, 1.7f, 0.6f, 1.2f},
                               {1.5f, -1.8f, 1.6f, 0.9f},   {-1.7f, 1.3f, -0.1f, -1.2f},
                               {1.1f, -1.32f, -1.03f, 1.54f}, {-1.8f, -2.0f, -0.5f, -0.9f}};
  const int k = rnd(sizeof(P) / sizeof(P[0]));
  float a = P[k][0], b = P[k][1], c = P[k][2], d = P[k][3];
  a += (rndf() - 0.5f) * 0.1f;
  b += (rndf() - 0.5f) * 0.1f;
  const float s = min(AW / 2 / (1 + fabsf(c)), AH / 2 / (1 + fabsf(d))) * 0.98f;
  float x = 0.1f, y = 0.1f;
  for (int i = 0; i < 480000; i++) {
    float nx = sinf(a * y) + c * cosf(a * x);
    float ny = sinf(b * x) + d * cosf(b * y);
    x = nx;
    y = ny;
    if (i > 100) inkSplat(AX + AW / 2 + x * s, AY + AH / 2 + y * s, 2.0f);
  }
}

// Retino a punti: la dimensione di ogni punto segue un campo di rumore.
static void drawHalftone() {
  const int s = 12;
  const float ox = rndf() * 100, oy = rndf() * 100, scale = 0.004f + rndf() * 0.004f;
  for (int r = 0; r * s < AH + s; r++) {
    for (int c = 0; c * s < AW + s; c++) {
      int x = AX + c * s + (r & 1) * s / 2, y = AY + r * s;
      float v = (fbm(x * scale + ox, y * scale + oy) - 0.25f) / 0.5f;
      float rad = fminf(v * s * 0.62f, s * 0.6f);
      if (rad > 0.4f) aaDisk(x, y, rad, G(15));
    }
  }
}

// ---------- pagina ----------

// Ordine casuale "a mazzo": ogni algoritmo esce una volta per giro, poi si rimescola
// (senza ripetere subito l'ultimo uscito).
void artNext() {
  if (artDeckPos >= ALGO_COUNT) {
    for (int i = 0; i < ALGO_COUNT; i++) artDeck[i] = i;
    for (int i = ALGO_COUNT - 1; i > 0; i--) {
      int j = esp_random() % (i + 1);
      int t = artDeck[i]; artDeck[i] = artDeck[j]; artDeck[j] = t;
    }
    if (artDeck[0] == artAlgo) {
      int t = artDeck[0]; artDeck[0] = artDeck[ALGO_COUNT - 1]; artDeck[ALGO_COUNT - 1] = t;
    }
    artDeckPos = 0;
  }
  artAlgo = artDeck[artDeckPos++];
  artSeed = esp_random();
}

static void drawArt() {
  rngState = artSeed * 2654435761u ^ 0x9E3779B9u;
  if (rngState == 0) rngState = 1;
  noiseSeed = rnd32();
  // Mondrian resta sempre in positivo: le sue campiture bianche sono parte del disegno
  inverted = artAlgo != ALGO_MONDRIAN && rnd(100) < 30;

  canvas.fillRect(AX, AY, AW, AH, G(0));
  switch (artAlgo) {
    case ALGO_FLOW: drawFlow(); break;
    case ALGO_CIRCLES: drawCircles(); break;
    case ALGO_TRUCHET: drawTruchet(); break;
    case ALGO_MONDRIAN: mondrianCell(AX, AY, AW, AH, 0); break;
    case ALGO_SPIRO: drawSpiro(); break;
    case ALGO_CONTOUR: drawContour(); break;
    case ALGO_VORONOI: drawVoronoi(); break;
    case ALGO_WAVES: drawWaves(); break;
    case ALGO_JULIA: drawJulia(); break;
    case ALGO_AUTOMATON: drawAutomaton(); break;
    case ALGO_PHYLLO: drawPhyllotaxis(); break;
    case ALGO_TREE: drawTree(); break;
    case ALGO_HARMONO: drawHarmonograph(); break;
    case ALGO_RIDGES: drawRidges(); break;
    case ALGO_ATTRACTOR: drawAttractor(); break;
    case ALGO_HALFTONE: drawHalftone(); break;
  }
}

void drawArtPanel() {
  drawArt();
}
