// PaperDesk - mini stazione da scrivania per M5Paper
// Un'unica schermata: ora, data, temperatura, umidita', meteo, batteria e stato WiFi
// in alto; calendario e citazione del giorno (Fortune) sotto.

#include <M5EPD.h>
#include "config.h"
#include "display.h"
#include "fortune.h"
#include "history.h"
#include "net.h"
#include "news.h"
#include "photo.h"
#include "pokemon.h"
#include "power.h"
#include "sensor.h"
#include "storage.h"
#include "timekeeping.h"
#include "ui.h"
#include "weather.h"
#include "wifi_setup.h"
#include "word.h"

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

// Pagine: la ghiera scorre le pagine; fuori dalla Home si torna da soli dopo
// NEWS_PAGE_TIMEOUT_MIN minuti dall'ultimo uso della ghiera.
static RTC_DATA_ATTR int32_t pageDeadline = 0;
// Svegliati dal deep sleep con il tasto ancora premuto, la pressione e' gia' stata usata:
// la si ignora finche' non viene rilasciata.
static bool pageKeyUsed = false;

static void goToPage(int page) {
  currentPage = page;
  if (page == PAGE_ART) artNext();  // a ogni visita una composizione diversa
  if (page == PAGE_POKEMON) pokemonVisit();  // e una carta diversa
  if (isTimedPage(page)) {  // Home, Foto e Calendario restano senza scadenza
    int minutes = page == PAGE_ART ? ART_REFRESH_MIN : NEWS_PAGE_TIMEOUT_MIN;
    pageDeadline = rtcSeconds() + minutes * 60;
  }
  render(true);  // le pagine hanno contenuti diversi: refresh completo, niente ombre
}

// =====================================================================
//  Azioni
// =====================================================================

// Anticipa un timer (minuti al prossimo aggiornamento) che scade a breve.
static void pullForward(int32_t& minutes) {
  if (minutes > 0 && minutes <= NET_BATCH_MIN) minutes = 0;
}

// Mostra nella barra in alto quale dato si sta scaricando (se SHOW_SYNC_PROGRESS: costa un
// aggiornamento dello schermo per ogni dato).
static bool beginSync(SyncTask task) {
  syncTask = task;
#if SHOW_SYNC_PROGRESS
  renderHeader();
  return true;
#else
  return false;
#endif
}

// Esegue in un'unica connessione WiFi tutto cio' che e' scaduto (orologio, citazione,
// meteo, notizie, foto) e ridisegna una sola volta alla fine. Quando la rete serve, si
// aggiornano insieme anche orologio, meteo e notizie che scadono entro NET_BATCH_MIN
// minuti, cosi' il WiFi non si riaccende subito dopo. La citazione si sceglie senza rete
// quando la copia locale del database e' valida. Restituisce true se ha ridisegnato lo
// schermo.
static bool networkTasks() {
  bool doSync = syncDue();
  bool doWeather = weatherDue();
  bool doFortune = fortuneDue();
  bool doNews = newsDue();
  bool doWord = wordDue();
  bool doPhoto = photoDue();
  bool doPokemon = pokemonDue();
  bool needNetwork = doSync || doWeather || doNews || doWord || doPhoto || doPokemon ||
                     (doFortune && fortuneNeedsNetwork());
  if (needNetwork) {
    pullForward(minutesToSync);
    pullForward(minutesToWeather);
    pullForward(minutesToNews);
    doSync = syncDue();
    doWeather = weatherDue();
    doNews = newsDue();
  }
  if (!doSync && !doWeather && !doFortune && !doNews && !doWord && !doPhoto && !doPokemon) {
    return false;
  }

  bool full = false, header = false, photoChanged = false, newsChanged = false;
  bool pokemonChanged = false;
  {
    WifiSession session(needNetwork);
    if (doSync) {
      if (beginSync(SYNC_CLOCK)) header = true;
      bool ok = syncTimeNtp();
      scheduleSync(ok);
      header = true;  // cambiano l'ora e l'icona di stato del WiFi
    }
    // dopo la sincronizzazione l'orario potrebbe essere cambiato: si rivaluta
    if (fortuneDue()) {
      if (fortuneNeedsNetwork() && beginSync(SYNC_QUOTE)) header = true;
      full = fortuneRefresh();
    }
    if (weatherDue()) {
      if (beginSync(SYNC_WEATHER)) header = true;
      if (weatherRefresh()) header = true;
    }
    // notizie e parola del giorno si ridisegnano solo se e' aperta la loro pagina
    if (newsDue()) {
      if (beginSync(SYNC_NEWS)) header = true;
      if (newsRefresh()) newsChanged = true;
    }
    if (wordDue()) {
      if (beginSync(SYNC_NEWS)) header = true;
      if (wordRefresh()) newsChanged = true;
    }
    if (photoDue()) {
      bool changed = photoRefresh();
      if (currentPage == PAGE_PHOTO) photoChanged = changed;
      else header = true;  // l'icona di sincronizzazione torna a riposo dopo il download
    }
    // la carta Pokemon ha una pagina a tutto schermo: si ridisegna solo per la carta nuova
    // (o quando l'icona di attesa lascia il posto alla carta precedente)
    if (pokemonDue()) pokemonChanged = pokemonRefresh();
    syncTask = SYNC_NONE;
  }

  if (currentPage == PAGE_POKEMON) {
    if (pokemonChanged) render(true);
    return pokemonChanged;
  }
  // la foto ha una pagina a tutto schermo: si ridisegna solo per la nuova foto
  if (currentPage == PAGE_PHOTO) {
    if (photoChanged) render(true);
    return photoChanged;
  }
  // la pagina Notizie non ha barra: si ridisegna solo per notizie o parola nuove (con un
  // refresh completo, perche' cambia tutto il contenuto)
  if (currentPage == PAGE_NEWS) {
    if (newsChanged) render(true);
    return newsChanged;
  }
  // le pagine Arte e Calendario non mostrano nulla di cio' che si e' aggiornato: non si ridisegnano
  if (currentPage == PAGE_ART || currentPage == PAGE_CALENDAR) return false;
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
    minutesToNews = 0;
    minutesToWord = 0;
    minutesToPhoto = 0;
    minutesToPokemon = 0;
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
  if (minutesToNews > -1000) minutesToNews -= elapsed;
  if (minutesToWord > -1000) minutesToWord -= elapsed;
  if (minutesToPhoto > -1000) minutesToPhoto -= elapsed;
  if (minutesToPokemon > -1000) minutesToPokemon -= elapsed;

  readSensor();
  historySample();
  updateCharging();
  if (criticalBattery()) {
    renderBatteryEmpty();
    powerOff();
    render(true);  // ancora acceso (USB): si riprende normalmente
  }

  // tempo scaduto: da Notizie e Stato si torna alla Home, l'arte si rigenera; foto e
  // calendario annuale non hanno scadenza
  bool redrawn = false;
  if (isTimedPage(currentPage) && (int32_t)(rtcSeconds() - pageDeadline) >= 0) {
    redrawn = true;
    goToPage(currentPage == PAGE_ART ? PAGE_ART : PAGE_HOME);
  }

  // se le attivita' di rete hanno ridisegnato, l'ora e i valori sono gia' aggiornati
  if (!networkTasks() && !redrawn && t.min % refreshEveryMin(t) == 0) renderHeader();
}

// Ghiera: G37 = pagina precedente, G39 = successiva. Tasto centrale premuto 2 secondi:
// configurazione WiFi.
static void handleInput() {
  if (M5.BtnL.isPressed() || M5.BtnR.isPressed() || M5.BtnP.isPressed()) {
    awakeUntil = millis() + AWAKE_WINDOW_MS;
  }
  bool prev = M5.BtnL.wasPressed(), next = M5.BtnR.wasPressed();
  if (pageKeyUsed) {
    prev = next = false;
    if (!M5.BtnL.isPressed() && !M5.BtnR.isPressed()) pageKeyUsed = false;
  }
  if (prev) goToPage((currentPage + PAGE_COUNT - 1) % PAGE_COUNT);
  else if (next) goToPage((currentPage + 1) % PAGE_COUNT);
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
  // sulla pagina Notizie il risveglio di solito non ridisegna nulla: i font si creano solo
  // se servono (ensureAllFonts)
  if (currentPage != PAGE_NEWS) initFonts(false);  // la barra in alto basta quasi sempre; il resto si crea in render()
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
  if (int dir = wakeButtonDir()) {
    pageKeyUsed = true;  // il tasto potrebbe essere ancora premuto: loop() non lo riconti
    goToPage((currentPage + PAGE_COUNT + dir) % PAGE_COUNT);
  }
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
  photoInit();
  readSensor();
  updateCharging();

  // primo avvio senza credenziali: propone la configurazione (una sola volta)
  if (wifiSsid.length() == 0 && !prefs.getBool("wifiAsked", false)) {
    prefs.putBool("wifiAsked", true);
    runWifiSetup(3UL * 60 * 1000);
  }

  // schermata subito visibile con l'icona di sincronizzazione attiva
  syncTask = wifiSsid.length() > 0 ? SYNC_CLOCK : SYNC_NONE;
  currentPage = PAGE_HOME;  // dopo un riavvio completo si parte dalla Home
  render(true);
  minutesToFortune = 0;
  minutesToNews = 0;
  weatherLocationChanged();  // all'avvio la posizione si ricava di nuovo dall'IP
  {
    // ora, citazione, meteo e notizie in un'unica connessione
    WifiSession session(wifiSsid.length() > 0);
    bool synced = ensureTime();
    syncTask = SYNC_NONE;
    scheduleSync(synced);
    if (fortuneDue()) fortuneRefresh();
    if (weatherDue()) weatherRefresh();
    if (newsDue()) newsRefresh();
    if (wordDue()) wordRefresh();
    if (photoDue()) photoRefresh();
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
