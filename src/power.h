#pragma once

#include <M5EPD.h>

int batteryPct();

// Tensione della batteria in mV (media di piu' letture).
int batteryMillivolts();

extern bool charging;
extern bool lowBattery;  // batteria scarica e non in carica: modalita' risparmio

// true se la batteria e' sotto CRITICAL_BATTERY_PCT, non in carica, per due letture di fila
// (dopo updateCharging()): va spento il dispositivo per non scaricare del tutto la cella.
bool criticalBattery();

// Spegne il dispositivo (l'e-ink conserva l'immagine). Con l'alimentazione USB puo'
// tornare: in quel caso si prosegue normalmente.
void powerOff();

// Ogni quanti minuti aggiornare lo schermo all'orario `t`: 1, o di piu' con batteria
// scarica o di notte (config.h).
int refreshEveryMin(const rtc_time_t& t);

// Dopo un risveglio dal deep sleep con il timer: impara di quanto il timer sbaglia e lo
// compensa nel prossimo sonno. `t` e' l'ora letta subito al risveglio. Restituisce true se
// ci si e' svegliati prima dell'aggiornamento previsto (e va atteso).
bool calibrateWakeTimer(const rtc_time_t& t);

// Da chiamare una volta al minuto: aggiorna `charging` e `lowBattery`.
void updateCharging();

// Imposta la frequenza della CPU. Da chiamare all'inizio di setup().
void powerInit();

// true se si riparte da un deep sleep (solo con DEEP_SLEEP).
bool isWarmBoot();

// Inizializzazione leggera dopo un deep sleep, al posto di M5.begin().
void wakeInit();

// true se il dispositivo e' stato svegliato dal deep sleep da un tasto (ghiera).
bool wokeByButton();

// Quale tasto della ghiera ha svegliato il deep sleep: -1 = G37 (pagina precedente),
// +1 = G39 (pagina successiva), 0 = nessuno.
int wakeButtonDir();

// Pausa a basso consumo tra un'iterazione del loop e la successiva: dorme fino
// all'inizio del minuto successivo (light sleep o deep sleep, secondo config.h) e si
// sveglia prima per la ghiera laterale. Con `awakeMs` > 0 si resta svegli ancora per
// quel tempo (il deep sleep viene rimandato, il light sleep dura al massimo quanto).
void idleWait(uint32_t awakeMs);
