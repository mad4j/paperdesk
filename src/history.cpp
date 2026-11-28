#include "history.h"
#include <M5EPD.h>
#include "display.h"
#include "sensor.h"
#include "storage.h"

static const int POINTS = 48;      // 24 ore a passi di 30 minuti
static const int SLOT_MIN = 30;
static const int TICK_SLOTS = 12;  // una riga verticale ogni 6 ore

// `slot` e' il numero di mezz'ora dal 1970 (ora locale) ridotto a 16 bit: serve a
// riconoscere i campioni vecchi, che restano nell'anello finche' non vengono sovrascritti.
struct Entry {
  uint16_t slot;
  int16_t temp;  // decimi di grado
  uint8_t hum;   // %
  uint8_t valid;
};

static RTC_DATA_ATTR Entry entries[POINTS];
static RTC_DATA_ATTR int32_t lastSlot = -1;

static const char* NVS_KEY = "sensHist";

static int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = y / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static int32_t currentSlot() {
  rtc_date_t d;
  rtc_time_t t;
  M5.RTC.getDate(&d);
  M5.RTC.getTime(&t);
  return daysFromCivil(d.year, d.mon, d.day) * (1440 / SLOT_MIN) +
         (t.hour * 60 + t.min) / SLOT_MIN;
}

static void save() {
  prefs.putBytes(NVS_KEY, entries, sizeof(entries));
}

void historyInit() {
  if (prefs.getBytesLength(NVS_KEY) == sizeof(entries)) {
    prefs.getBytes(NVS_KEY, entries, sizeof(entries));
  }
}

void historySample() {
  int32_t slot = currentSlot();
  if (slot == lastSlot) return;
  lastSlot = slot;
  entries[slot % POINTS] = {(uint16_t)(slot & 0xFFFF), (int16_t)lroundf(curTemp * 10),
                            (uint8_t)constrain(lroundf(curHum), 0, 100), 1};
  if (slot % 2 == 0) save();  // una volta all'ora
}

void historyDraw(HistoryKind kind, int x, int y, int w, int h) {
  const int32_t now = currentSlot();
  float v[POINTS];
  bool ok[POINTS];
  float lo = 1e9f, hi = -1e9f;
  for (int i = 0; i < POINTS; i++) {
    int32_t slot = now - (POINTS - 1) + i;
    const Entry& e = entries[slot % POINTS];
    if (i == POINTS - 1) {  // l'ultimo punto e' sempre la lettura corrente
      v[i] = kind == HISTORY_TEMP ? curTemp : curHum;
      ok[i] = true;
    } else {
      ok[i] = e.valid && e.slot == (uint16_t)(slot & 0xFFFF);
      v[i] = kind == HISTORY_TEMP ? e.temp / 10.0f : (float)e.hum;
    }
    if (ok[i]) {
      lo = min(lo, v[i]);
      hi = max(hi, v[i]);
    }
  }
  // scala con un'ampiezza minima, per non trasformare il rumore in grandi oscillazioni
  float span = max(hi - lo, kind == HISTORY_TEMP ? 4.0f : 20.0f);
  lo = (hi + lo) / 2 - span / 2;

  const int pad = 3;  // spazio per il punto finale
  const int gx = x + pad, gw = w - 2 * pad - 1;
  const int gy = y + pad, gh = h - 2 * pad - 1;
  auto px = [&](int i) { return gx + i * gw / (POINTS - 1); };
  auto py = [&](int i) { return gy + gh - lroundf((v[i] - lo) / span * gh); };

  for (int i = 0; i < POINTS; i++) {
    if ((now - (POINTS - 1) + i) % TICK_SLOTS == 0) canvas.drawFastVLine(px(i), y, h, C_GRID);
  }
  canvas.drawFastHLine(x, y + h - 1, w, C_GRID);

  for (int i = 0; i < POINTS; i++) {
    if (!ok[i]) continue;
    bool linked = (i > 0 && ok[i - 1]) || (i < POINTS - 1 && ok[i + 1]);
    if (i > 0 && ok[i - 1]) canvas.drawLine(px(i - 1), py(i - 1), px(i), py(i), 2, C_TEXT);
    else if (!linked) canvas.fillCircle(px(i), py(i), 1, C_TEXT);
  }
  canvas.fillCircle(px(POINTS - 1), py(POINTS - 1), 3, C_TEXT);
}
