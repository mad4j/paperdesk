#include "history.h"
#include <M5EPD.h>
#include "storage.h"
#include "timekeeping.h"

static const int SAVE_EVERY = 6;  // salva lo storico in NVS ogni N campioni

// Lo stato che deve sopravvivere al deep sleep sta in memoria RTC (RTC_DATA_ATTR);
// senza deep sleep e' semplice RAM.
RTC_DATA_ATTR History hist = {};
static RTC_DATA_ATTR int lastSlot = -1;
static RTC_DATA_ATTR int samplesSinceSave = 0;

float curTemp = 0;
float curHum = 0;

void readSensor() {
  M5.SHT30.UpdateData();
  curTemp = M5.SHT30.GetTemperature() + TEMP_OFFSET;
  curHum = M5.SHT30.GetRelHumidity();
}

static void clearSeries(int16_t* a) {
  for (int i = 0; i < SLOTS; i++) a[i] = NO_DATA;
}

static void saveHistory() {
  prefs.putBytes("hist2", &hist, sizeof(hist));
}

void loadHistory() {
  prefs.remove("hist");
  bool ok = prefs.getBytesLength("hist2") == sizeof(hist) &&
            prefs.getBytes("hist2", &hist, sizeof(hist)) == sizeof(hist);
  if (!ok) {
    hist.day = 0;
    clearSeries(hist.temp);
    clearSeries(hist.tempPrev);
    clearSeries(hist.hum);
    clearSeries(hist.humPrev);
  }
}

int currentSlot() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  return ((int)t.hour * 60 + (int)t.min) / SAMPLE_INTERVAL_MIN;
}

bool sampleDue() {
  return currentSlot() != lastSlot;
}

void checkDayRollover() {
  int32_t today = dayNumber();
  if (today == hist.day) return;
  if (today == hist.day + 1) {
    memcpy(hist.tempPrev, hist.temp, sizeof(hist.temp));
    memcpy(hist.humPrev, hist.hum, sizeof(hist.hum));
  } else {
    clearSeries(hist.tempPrev);
    clearSeries(hist.humPrev);
  }
  clearSeries(hist.temp);
  clearSeries(hist.hum);
  hist.day = today;
  saveHistory();
}

void recordSample() {
  int slot = currentSlot();
  lastSlot = slot;
  hist.temp[slot] = (int16_t)lroundf(curTemp * 10);
  hist.hum[slot] = (int16_t)lroundf(curHum * 10);
  if (++samplesSinceSave >= SAVE_EVERY) {
    samplesSinceSave = 0;
    saveHistory();
  }
}

void hourlyAverage(const int16_t* data, float* out) {
  const int perHour = 60 / SAMPLE_INTERVAL_MIN;
  for (int h = 0; h < 24; h++) {
    float sum = 0;
    int n = 0;
    for (int i = 0; i < perHour; i++) {
      int16_t v = data[h * perHour + i];
      if (v != NO_DATA) {
        sum += v / 10.0f;
        n++;
      }
    }
    out[h] = n ? sum / n : NAN;
  }
}
