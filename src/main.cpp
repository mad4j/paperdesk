// PaperDesk - mini stazione da scrivania per M5Paper
// Un'unica schermata: ora, data, temperatura, umidita', meteo, batteria e stato WiFi
// in alto; calendario e citazione del giorno (Fortune) sotto.

#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "fortune.h"
#include "history.h"
#include "net.h"
#include "power.h"
#include "sensor.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"
#include "weather.h"
#include "wifi_setup.h"

static RTC_DATA_ATTR int lastMinute = -1;

// Con il deep sleep il tasto centrale non puo' svegliare il dispositivo: dopo un
// risveglio con la ghiera (o la pressione di un tasto) si resta svegli per qualche
// secondo, il tempo di tenere premuto il tasto centrale per la configurazione WiFi.
static const uint32_t AWAKE_WINDOW_MS = 8000;
static uint32_t awakeUntil = 0;

static uint32_t awakeLeftMs() {
  int32_t left = (int32_t)(awakeUntil - millis());
  return awakeUntil != 0 && left > 0 ? (uint32_t)left : 0;
}

// =====================================================================
//  Azioni
// =====================================================================

// Esegue in un'unica connessione WiFi tutto cio' che e' scaduto (orologio, citazione,
// meteo) e ridisegna una sola volta alla fine. La citazione si sceglie senza rete quando
// la copia locale del database e' valida. Restituisce true se ha ridisegnato lo schermo.
static bool networkTasks() {
  bool doSync = syncDue();
  bool doWeather = weatherDue();
  bool doFortune = fortuneDue();
  if (!doSync && !doWeather && !doFortune) return false;

  bool full = false, header = false;
  {
    WifiSession session(doSync || doWeather || (doFortune && fortuneNeedsNetwork()));
    if (doSync) {
      syncing = true;
#if SHOW_SYNC_PROGRESS
      renderHeader();
#endif
      bool ok = syncTimeNtp();
      syncing = false;
      scheduleSync(ok);
      header = true;  // cambiano l'ora e l'icona di stato del WiFi
    }
    // dopo la sincronizzazione l'orario potrebbe essere cambiato: si rivaluta
    if (fortuneDue()) full = fortuneRefresh();
    if (weatherDue() && weatherRefresh()) header = true;
  }

  if (full) render(false);
  else if (header) renderHeader();
  return full || header;
}

// Si apre tenendo premuto il tasto centrale per 2 secondi (o al primo avvio senza
// credenziali).
static void openWifiSetup() {
  bool changed = runWifiSetup();
  render(true);  // lo schermo mostra ancora la configurazione WiFi
  if (changed && wifiSsid.length() > 0) {
    minutesToSync = 0;
    minutesToFortune = 0;
    weatherLocationChanged();
    networkTasks();
  }
}

// Elaborazione di un cambio di minuto: sensore, stato batteria, attivita' di rete, schermo.
// `elapsed` puo' essere > 1 se si e' dormito piu' a lungo (batteria scarica o notte).
static void minuteTick(const rtc_time_t& t) {
  int elapsed = (t.min - lastMinute + 60) % 60;
  lastMinute = t.min;
  if (minutesToSync > -1000) minutesToSync -= elapsed;
  if (minutesToFortune > -1000) minutesToFortune -= elapsed;
  if (minutesToWeather > -1000) minutesToWeather -= elapsed;

  readSensor();
  historySample();
  updateCharging();
  if (criticalBattery()) {
    renderBatteryEmpty();
    powerOff();
    render(true);  // ancora acceso (USB): si riprende normalmente
  }

  // se le attivita' di rete hanno ridisegnato, l'ora e i valori sono gia' aggiornati
  if (!networkTasks() && t.min % refreshEveryMin(t) == 0) renderHeader();
}

// Tasto centrale premuto 2 secondi: configurazione WiFi.
static void handleInput() {
  if (M5.BtnL.isPressed() || M5.BtnR.isPressed() || M5.BtnP.isPressed()) {
    awakeUntil = millis() + AWAKE_WINDOW_MS;
  }
  if (M5.BtnP.pressedFor(2000)) openWifiSetup();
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
  initFonts(false);  // la barra in alto basta quasi sempre; il resto si crea in render()
  storageBegin();
  loadWifi();

  rtc_time_t t;
  M5.RTC.getTime(&t);
  // il timer di risveglio e' impreciso: se ci si sveglia un attimo prima del cambio
  // di minuto, si attende invece di tornare a dormire
  bool timerWake = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;
  bool early = calibrateWakeTimer(t) || (timerWake && t.min == lastMinute);
  if (early) {
    int start = t.min;
    for (int i = 0; i < 50 && t.min == start; i++) {
      delay(100);
      M5.RTC.getTime(&t);
    }
  }
  if (t.min != lastMinute) minuteTick(t);  // legge il sensore
  else readSensor();                       // altrimenti serve per eventuali ridisegni
  if (wokeByButton()) awakeUntil = millis() + AWAKE_WINDOW_MS;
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

  storageBegin();
  loadWifi();
  historyInit();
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
  minutesToFortune = 0;
  weatherLocationChanged();  // all'avvio la posizione si ricava di nuovo dall'IP
  {
    // ora, citazione e meteo in un'unica connessione
    WifiSession session(wifiSsid.length() > 0);
    bool synced = ensureTime();
    syncing = false;
    scheduleSync(synced);
    if (fortuneDue()) fortuneRefresh();
    if (weatherDue()) weatherRefresh();
  }

  rtc_time_t t;
  M5.RTC.getTime(&t);
  lastMinute = t.min;
  historySample();  // l'ora e' ora sincronizzata

  render(true);
}

void loop() {
  M5.update();
  handleInput();
  networkTasks();

  // controlla il minuto dell'RTC una volta al secondo
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck > 1000) {
    lastCheck = millis();
    rtc_time_t t;
    M5.RTC.getTime(&t);
    if (t.min != lastMinute) minuteTick(t);
  }
  idleWait(awakeLeftMs());
}
