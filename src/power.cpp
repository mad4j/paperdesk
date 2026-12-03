#include "power.h"
#include <M5EPD.h>
#include <driver/rtc_io.h>
#include "config.h"
#include "timekeeping.h"
#include "ui.h"

// Ghiera laterale: su = pagina precedente (G37), giu' = successiva (G39).
// Sono i soli tasti che possono svegliare il deep sleep (uno con ext0, uno con ext1).
static bool anyButtonDown() {
  return digitalRead(M5EPD_KEY_LEFT_PIN) == LOW || digitalRead(M5EPD_KEY_PUSH_PIN) == LOW ||
         digitalRead(M5EPD_KEY_RIGHT_PIN) == LOW;
}

// getBatteryVoltage() fa gia' la media di 8 campioni; se ne mediano altre 4 letture
// per attenuare i disturbi.
static int batteryMv() {
  uint32_t sum = 0;
  const int reads = 4;
  for (int i = 0; i < reads; i++) {
    sum += M5.getBatteryVoltage();
    if (i < reads - 1) delay(2);
  }
  return (int)(sum / reads);
}

// Curva di scarica tipica di una LiPo (la tensione cala poco a meta' carica e molto agli
// estremi), con gli estremi della scala di lettura del M5Paper: 3300 mV = 0%, 4350 mV = 100%.
static const struct { int16_t mv; uint8_t pct; } BATTERY_CURVE[] = {
    {3300, 0},  {3684, 5},  {3774, 10}, {3819, 20}, {3865, 30}, {3898, 40},
    {3944, 50}, {3977, 60}, {4068, 70}, {4147, 80}, {4248, 90}, {4350, 100},
};

static int pctFromMv(int mv) {
  const int n = sizeof(BATTERY_CURVE) / sizeof(BATTERY_CURVE[0]);
  if (mv <= BATTERY_CURVE[0].mv) return 0;
  if (mv >= BATTERY_CURVE[n - 1].mv) return 100;
  int i = 1;
  while (mv > BATTERY_CURVE[i].mv) i++;
  int dmv = BATTERY_CURVE[i].mv - BATTERY_CURVE[i - 1].mv;
  int dp = BATTERY_CURVE[i].pct - BATTERY_CURVE[i - 1].pct;
  return BATTERY_CURVE[i - 1].pct + (mv - BATTERY_CURVE[i - 1].mv) * dp / dmv;
}

// Durante la carica la tensione misurata e' gonfiata dalla corrente del caricabatterie (a
// meta' carica si legge gia' ~100%) e l'M5Paper non ha un misuratore di carica: il livello si
// stima dall'ultimo valore a riposo piu' il tempo trascorso in carica, senza superare quello
// dedotto dalla tensione. Lo stato sta in memoria RTC per sopravvivere al deep sleep.
static RTC_DATA_ATTR int restPct = -1;          // ultimo livello misurato non in carica
static RTC_DATA_ATTR int32_t chargeSince = 0;   // rtcSeconds() all'inizio della carica

int batteryPct() {
  const int pct = pctFromMv(batteryMv());
  if (!charging || restPct < 0 || chargeSince == 0 || !rtcPlausible()) return pct;
  const int32_t seconds = max((int32_t)0, rtcSeconds() - chargeSince);
  const int estimate = restPct + (int)((int64_t)seconds * BATTERY_CHARGE_PCT_PER_HOUR / 3600);
  return min(min(estimate, 100), pct);
}

int batteryMillivolts() {
  return batteryMv();
}

// Lo stato che deve sopravvivere al deep sleep sta in memoria RTC (RTC_DATA_ATTR);
// senza deep sleep e' semplice RAM.
RTC_DATA_ATTR bool charging = false;
RTC_DATA_ATTR bool lowBattery = false;
static RTC_DATA_ATTR int criticalStreak = 0;

// L'M5Paper non espone lo stato di carica: lo si deduce dalla tensione. In carica
// se e' molto alta (alimentazione USB) oppure se sale rispetto a pochi minuti fa;
// si esce dallo stato se la tensione scende.
void updateCharging() {
  static const int N = 5;
  static RTC_DATA_ATTR int hist[N];
  static RTC_DATA_ATTR int count = 0;

  int mv = batteryMv();
  const bool wasCharging = charging;
  int oldMv = mv;  // lettura piu' vecchia: la tensione non era ancora salita per la carica
  if (count == N) {
    oldMv = hist[0];
    int delta = mv - hist[0];
    if (delta >= BATTERY_RISE_MV) charging = true;
    else if (delta <= -BATTERY_RISE_MV / 2) charging = false;
    memmove(hist, hist + 1, (N - 1) * sizeof(int));
    hist[N - 1] = mv;
  } else {
    hist[count++] = mv;
  }
  if (mv >= BATTERY_CHARGING_MV) charging = true;
  if (!charging) {
    restPct = pctFromMv(oldMv);
    chargeSince = 0;
  } else if (!wasCharging || chargeSince == 0) {
    chargeSince = rtcPlausible() ? rtcSeconds() : 0;
  }
  // all'inizio della ricarica il WiFi non pesa sulla batteria: si risincronizza l'orologio,
  // al massimo una volta all'ora
  if (charging && !wasCharging && lastSyncOk &&
      minutesToSync <= CLOCK_SYNC_HOURS * 60 - 60) {
    minutesToSync = 0;
  }
  int pct = pctFromMv(mv);
  lowBattery = !charging && pct < LOW_BATTERY_PCT;

  // Livello critico: serve lo storico completo (altrimenti la ricarica non e' ancora
  // riconoscibile) e due letture consecutive, per non reagire a un calo momentaneo.
  bool critical = CRITICAL_BATTERY_PCT > 0 && !charging && count == N &&
                  pct < CRITICAL_BATTERY_PCT;
  criticalStreak = critical ? min(criticalStreak + 1, 100) : 0;
}

bool criticalBattery() {
  return criticalStreak >= 2;
}

void powerOff() {
  M5.shutdown();
  delay(1000);  // con l'alimentazione USB il dispositivo potrebbe restare acceso
  criticalStreak = 0;
}

void powerInit() {
  setCpuFrequencyMhz(CPU_FREQ_MHZ);
}

static bool isNight(int hour) {
#if NIGHT_REFRESH_MIN > 1
  const int from = NIGHT_START_HOUR, to = NIGHT_END_HOUR;
  if (from == to) return false;
  return from < to ? (hour >= from && hour < to) : (hour >= from || hour < to);
#else
  return false;
#endif
}

int refreshEveryMin(const rtc_time_t& t) {
  // Notizie non mostra nulla che cambi di minuto in minuto: ci si sveglia solo per
  // sensore e timer
  if (currentPage == PAGE_NEWS || currentPage == PAGE_POKEMON) return NEWS_WAKE_MIN;
  // su Arte e Stato si aggiorna ogni minuto: il ritorno automatico non deve ritardare
  if (isTimedPage(currentPage)) return 1;
  int every = 1;
  if (lowBattery) every = max(every, (int)LOW_BATTERY_REFRESH_MIN);
  if (isNight(t.hour)) every = max(every, (int)NIGHT_REFRESH_MIN);
  return every;
}

#if DEEP_SLEEP

// Il timer del deep sleep usa l'oscillatore RC interno, che sbaglia di qualche punto
// percentuale: senza correzione ci si sveglia in anticipo e si resta svegli ad aspettare il
// cambio di minuto. Si impara l'errore osservato al risveglio (in ppm) e lo si compensa.
static RTC_DATA_ATTR int32_t timerDriftPpm = 0;
static RTC_DATA_ATTR int32_t lastSleepMs = 0;
static RTC_DATA_ATTR int8_t targetMin = -1;

bool calibrateWakeTimer(const rtc_time_t& t) {
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER || targetMin < 0 ||
      lastSleepMs <= 0) {
    return false;
  }
  int32_t errMs = 0;  // > 0: si e' dormito troppo poco
  bool early = t.min == (targetMin + 59) % 60;
  if (early) errMs = (60 - t.sec) * 1000;
  else if (t.min == targetMin && t.sec >= 2) errMs = -(t.sec - 1) * 1000;
  targetMin = -1;
  if (errMs == 0) return early;
  // mezzo guadagno: l'RTC ha risoluzione di un secondo
  int64_t delta = (int64_t)errMs * 1000000 / lastSleepMs / 2;
  timerDriftPpm = (int32_t)constrain((int64_t)timerDriftPpm + delta, -100000, 100000);
  return early;
}
// Durante il deep sleep l'alimentazione principale (GPIO 2) e quella del controller
// e-ink (GPIO 23) vanno mantenute con il "hold", altrimenti la scheda si spegne.
static const gpio_num_t HELD_PINS[] = {(gpio_num_t)M5EPD_MAIN_PWR_PIN,
                                       (gpio_num_t)M5EPD_EXT_PWR_EN_PIN,
                                       (gpio_num_t)M5EPD_EPD_PWR_EN_PIN};

bool isWarmBoot() {
  return esp_reset_reason() == ESP_RST_DEEPSLEEP;
}

// Come M5.begin() ma senza lo spegnimento/riaccensione dell'e-ink, cosi' l'immagine
// e il controller restano com'erano.
void wakeInit() {
  for (gpio_num_t p : HELD_PINS) {  // livello alto prima di rilasciare l'hold: niente glitch
    gpio_set_level(p, 1);
    gpio_set_direction(p, GPIO_MODE_OUTPUT);
  }
  gpio_deep_sleep_hold_dis();
  for (gpio_num_t p : HELD_PINS) gpio_hold_dis(p);
  rtc_gpio_deinit((gpio_num_t)M5EPD_KEY_LEFT_PIN);
  rtc_gpio_deinit((gpio_num_t)M5EPD_KEY_RIGHT_PIN);
  pinMode(M5EPD_KEY_LEFT_PIN, INPUT);
  pinMode(M5EPD_KEY_PUSH_PIN, INPUT);
  pinMode(M5EPD_KEY_RIGHT_PIN, INPUT);

  M5.EPD.begin(M5EPD_SCK_PIN, M5EPD_MOSI_PIN, M5EPD_MISO_PIN, M5EPD_CS_PIN,
               M5EPD_BUSY_PIN);
  M5.EPD.SetRotation(0);
  Wire.begin(21, 22, (uint32_t)400000U);
  M5.BatteryADCBegin();
}

bool wokeByButton() {
  esp_sleep_wakeup_cause_t c = esp_sleep_get_wakeup_cause();
  return c == ESP_SLEEP_WAKEUP_EXT0 || c == ESP_SLEEP_WAKEUP_EXT1;
}

int wakeButtonDir() {
  esp_sleep_wakeup_cause_t c = esp_sleep_get_wakeup_cause();
  return c == ESP_SLEEP_WAKEUP_EXT0 ? -1 : (c == ESP_SLEEP_WAKEUP_EXT1 ? 1 : 0);
}

// Dorme fino al prossimo aggiornamento dello schermo (inizio del prossimo minuto, o del
// prossimo multiplo di refreshEveryMin() con batteria scarica o di notte). Si sveglia
// anche con la ghiera laterale. Non ritorna: al risveglio riparte setup().
static void deepSleepUntilNextRefresh() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  int every = refreshEveryMin(t);
  int mins = every - (t.min % every);
  int64_t nominalMs = ((int64_t)mins * 60 - t.sec) * 1000 + 100;
  lastSleepMs = (int32_t)nominalMs;
  targetMin = (t.min + mins) % 60;
  int64_t ms = nominalMs + nominalMs * timerDriftPpm / 1000000;

  M5.EPD.StandBy();
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)M5EPD_KEY_LEFT_PIN, 0);
  esp_sleep_enable_ext1_wakeup(1ULL << M5EPD_KEY_RIGHT_PIN, ESP_EXT1_WAKEUP_ALL_LOW);
  for (gpio_num_t p : HELD_PINS) gpio_hold_en(p);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}

void idleWait(uint32_t awakeMs) {
  if (awakeMs > 0 || anyButtonDown()) {
    delay(30);
    return;
  }
  deepSleepUntilNextRefresh();
}

#else

bool calibrateWakeTimer(const rtc_time_t&) { return false; }
bool isWarmBoot() { return false; }
void wakeInit() {}
bool wokeByButton() { return false; }
int wakeButtonDir() { return 0; }

void idleWait(uint32_t awakeMs) {
#if LIGHT_SLEEP
  // finche' un tasto e' premuto non si dorme: la pressione lunga va letta
  if (anyButtonDown()) {
    delay(30);
    return;
  }
  rtc_time_t t;
  M5.RTC.getTime(&t);
  uint32_t ms = (60 - t.sec) * 1000UL + 100;
  if (awakeMs > 0 && awakeMs < ms) ms = awakeMs;
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  gpio_wakeup_enable((gpio_num_t)M5EPD_KEY_LEFT_PIN, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable((gpio_num_t)M5EPD_KEY_PUSH_PIN, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable((gpio_num_t)M5EPD_KEY_RIGHT_PIN, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_light_sleep_start();
#else
  delay(30);
#endif
}

#endif
