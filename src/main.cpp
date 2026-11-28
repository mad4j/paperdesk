// PaperDesk - mini stazione da scrivania per M5Paper
// Pannelli: "Orologio" (ora, data, temperatura e umidita' correnti e il loro
// andamento) e "Fortune" (citazione del giorno). Si cambia pannello con la ghiera
// laterale (G37 = precedente, G39 = successivo).

#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "fortune.h"
#include "history.h"
#include "net.h"
#include "power.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"
#include "weather.h"
#include "wifi_setup.h"

static RTC_DATA_ATTR int lastMinute = -1;

// Dopo un risveglio con la ghiera ancora premuta, la pressione e' gia' stata gestita:
// quella rilevata dal loop va ignorata.
static bool ignoreUpPress = false;
static bool ignoreDownPress = false;

// =====================================================================
//  Azioni
// =====================================================================

static void syncClock(bool fullFirst = false) {
  syncing = true;
  render(fullFirst);
  bool ok = syncTimeNtp();
  syncing = false;
  scheduleSync(ok);
  checkDayRollover();
  render(true);
}

// Si apre tenendo premuto il tasto centrale per 2 secondi (o al primo avvio senza
// credenziali).
static void openWifiSetup() {
  bool changed = runWifiSetup();
  if (changed && wifiSsid.length() > 0) {
    minutesToFortune = 0;
    weatherLocationChanged();
    syncClock(true);
  } else {
    render(true);
  }
}

static void refreshFortune() {
  bool ok = fortuneRefresh();
  if (ok && curPanel == PANEL_FORTUNE) render(false);
}

static void refreshWeather() {
  bool ok = weatherRefresh();
  if (ok && curPanel == PANEL_CLOCK) render(false);
}

// Elaborazione di un cambio di minuto: storico, sensore, stato batteria, schermo.
// `elapsed` puo' essere > 1 se si e' dormito piu' a lungo (modalita' batteria scarica).
static void minuteTick(const rtc_time_t& t, bool draw = true) {
  int elapsed = (t.min - lastMinute + 60) % 60;
  lastMinute = t.min;
  if (minutesToSync > -1000) minutesToSync -= elapsed;
  if (minutesToFortune > -1000) minutesToFortune -= elapsed;
  if (minutesToWeather > -1000) minutesToWeather -= elapsed;

  checkDayRollover();
  readSensor();
  updateCharging();
  if (sampleDue()) recordSample();

  // il pannello Fortune e' statico: non serve ridisegnarlo ogni minuto
  int every = lowBattery ? LOW_BATTERY_REFRESH_MIN : 1;
  if (draw && curPanel == PANEL_CLOCK && t.min % every == 0) render();
}

// Ghiera laterale: su = pannello precedente, giu' = successivo.
// Tasto centrale premuto 2 secondi: configurazione WiFi.
static void handleInput() {
  if (M5.BtnP.pressedFor(2000)) {
    openWifiSetup();
    return;
  }
  if (M5.BtnL.wasPressed()) {
    if (ignoreUpPress) ignoreUpPress = false;
    else changePanel(-1, false);
  }
  if (M5.BtnR.wasPressed()) {
    if (ignoreDownPress) ignoreDownPress = false;
    else changePanel(1, false);
  }
}

// =====================================================================
//  Setup / loop
// =====================================================================

#if DEEP_SLEEP
// Risveglio dal deep sleep: lo stato e' in memoria RTC e lo schermo e' ancora acceso.
static void warmStart() {
  wakeInit();
  M5.RTC.begin();
  M5.SHT30.Begin();
  canvas.createCanvas(W, H);
  initFonts();
  storageBegin();
  loadWifi();
  readSensor();

  rtc_time_t t;
  M5.RTC.getTime(&t);
  // il timer di risveglio e' impreciso: se ci si sveglia un attimo prima del cambio
  // di minuto, si attende invece di tornare a dormire
  if (t.min == lastMinute && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    for (int i = 0; i < 50 && t.min == lastMinute; i++) {
      delay(100);
      M5.RTC.getTime(&t);
    }
  }

  // la ghiera che ha svegliato il dispositivo cambia pannello
  WakeButton wb = wakeButton();
  if (t.min != lastMinute) minuteTick(t, wb == WAKE_NONE);
  if (wb == WAKE_UP) {
    ignoreUpPress = digitalRead(M5EPD_KEY_LEFT_PIN) == LOW;
    changePanel(-1, false);
  } else if (wb == WAKE_DOWN) {
    ignoreDownPress = digitalRead(M5EPD_KEY_RIGHT_PIN) == LOW;
    changePanel(1, false);
  }
}
#endif

void setup() {
  powerInit();
  timekeepingInit();

#if DEEP_SLEEP
  if (isWarmBoot()) {
    warmStart();
    return;
  }
#endif

  // SD, seriale e touch non sono usati: lasciarli spenti risparmia corrente
  M5.begin(false, false, false, true, true);
  M5.EPD.SetRotation(0);  // 0 = orizzontale 960x540 (90 sarebbe verticale)
  M5.EPD.Clear(true);
  M5.RTC.begin();
  M5.SHT30.Begin();

  canvas.createCanvas(W, H);
  initFonts();

  curPanel = PANEL_CLOCK;
  storageBegin();
  loadHistory();
  loadWifi();
  fortuneInit();
  weatherInit();
  readSensor();
  updateCharging();

  // primo avvio senza credenziali: propone la configurazione (una sola volta)
  if (wifiSsid.length() == 0 && !prefs.getBool("wifiAsked", false)) {
    prefs.putBool("wifiAsked", true);
    runWifiSetup(3UL * 60 * 1000);
  }

  // schermata subito visibile con l'icona di sincronizzazione attiva
  syncing = wifiSsid.length() > 0;
  render(true);
  bool synced = ensureTime();
  syncing = false;
  scheduleSync(synced);
  minutesToFortune = 0;
  weatherLocationChanged();  // all'avvio la posizione si ricava di nuovo dall'IP
  checkDayRollover();

  rtc_time_t t;
  M5.RTC.getTime(&t);
  lastMinute = t.min;

  recordSample();
  render(true);
}

void loop() {
  M5.update();
  handleInput();
  if (syncDue()) syncClock();
  if (fortuneDue()) refreshFortune();
  if (weatherDue()) refreshWeather();
  uiTick();

  // controlla il minuto dell'RTC una volta al secondo
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck > 1000) {
    lastCheck = millis();
    rtc_time_t t;
    M5.RTC.getTime(&t);
    if (t.min != lastMinute) minuteTick(t);
  }
  idleWait(uiPendingMs());
}
