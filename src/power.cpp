#include "power.h"
#include <M5EPD.h>
#include <driver/rtc_io.h>
#include "config.h"

// Ghiera laterale: su = pannello precedente (G37), giu' = successivo (G39).
// Sono i soli tasti che possono svegliare il deep sleep (uno con ext0, uno con ext1).
static bool anyButtonDown() {
  return digitalRead(M5EPD_KEY_LEFT_PIN) == LOW || digitalRead(M5EPD_KEY_PUSH_PIN) == LOW ||
         digitalRead(M5EPD_KEY_RIGHT_PIN) == LOW;
}

int batteryPct() {
  int mv = (int)M5.getBatteryVoltage();
  int p = (mv - 3300) * 100 / (4350 - 3300);
  return constrain(p, 0, 100);
}

// Lo stato che deve sopravvivere al deep sleep sta in memoria RTC (RTC_DATA_ATTR);
// senza deep sleep e' semplice RAM.
RTC_DATA_ATTR bool charging = false;
RTC_DATA_ATTR bool lowBattery = false;

// L'M5Paper non espone lo stato di carica: lo si deduce dalla tensione. In carica
// se e' molto alta (alimentazione USB) oppure se sale rispetto a pochi minuti fa;
// si esce dallo stato se la tensione scende.
void updateCharging() {
  static const int N = 5;
  static RTC_DATA_ATTR int hist[N];
  static RTC_DATA_ATTR int count = 0;

  int mv = (int)M5.getBatteryVoltage();
  if (count == N) {
    int delta = mv - hist[0];
    if (delta >= BATTERY_RISE_MV) charging = true;
    else if (delta <= -BATTERY_RISE_MV / 2) charging = false;
    memmove(hist, hist + 1, (N - 1) * sizeof(int));
    hist[N - 1] = mv;
  } else {
    hist[count++] = mv;
  }
  if (mv >= BATTERY_CHARGING_MV) charging = true;
  lowBattery = !charging && batteryPct() < LOW_BATTERY_PCT;
}

void powerInit() {
  setCpuFrequencyMhz(CPU_FREQ_MHZ);
}

#if DEEP_SLEEP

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

WakeButton wakeButton() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_EXT0: return WAKE_UP;
    case ESP_SLEEP_WAKEUP_EXT1: return WAKE_DOWN;
    default: return WAKE_NONE;
  }
}

// Dorme fino al prossimo aggiornamento dello schermo (inizio del prossimo minuto, o del
// prossimo multiplo di LOW_BATTERY_REFRESH_MIN con batteria scarica). Si sveglia anche
// con la ghiera laterale. Non ritorna: al risveglio riparte setup().
static void deepSleepUntilNextRefresh() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  int every = lowBattery ? LOW_BATTERY_REFRESH_MIN : 1;
  int mins = every - (t.min % every);
  uint64_t ms = ((uint64_t)mins * 60 - t.sec) * 1000ULL + 100;

  M5.EPD.StandBy();
  esp_sleep_enable_timer_wakeup(ms * 1000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)M5EPD_KEY_LEFT_PIN, 0);
  esp_sleep_enable_ext1_wakeup(1ULL << M5EPD_KEY_RIGHT_PIN, ESP_EXT1_WAKEUP_ALL_LOW);
  for (gpio_num_t p : HELD_PINS) gpio_hold_en(p);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}

void idleWait(uint32_t uiTimeoutMs) {
  if (uiTimeoutMs > 0 || anyButtonDown()) {
    delay(30);
    return;
  }
  deepSleepUntilNextRefresh();
}

#else

bool isWarmBoot() { return false; }
void wakeInit() {}
WakeButton wakeButton() { return WAKE_NONE; }

void idleWait(uint32_t uiTimeoutMs) {
#if LIGHT_SLEEP
  // finche' un tasto e' premuto non si dorme: la pressione lunga va letta
  if (anyButtonDown()) {
    delay(30);
    return;
  }
  rtc_time_t t;
  M5.RTC.getTime(&t);
  uint32_t ms = (60 - t.sec) * 1000UL + 100;
  if (uiTimeoutMs > 0 && uiTimeoutMs < ms) ms = uiTimeoutMs;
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
