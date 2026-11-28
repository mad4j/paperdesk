#pragma once

#include <Arduino.h>

int batteryPct();

extern bool charging;
extern bool lowBattery;  // batteria scarica e non in carica: modalita' risparmio

// Da chiamare una volta al minuto: aggiorna `charging` e `lowBattery`.
void updateCharging();

// Imposta la frequenza della CPU. Da chiamare all'inizio di setup().
void powerInit();

// true se si riparte da un deep sleep (solo con DEEP_SLEEP).
bool isWarmBoot();

// Inizializzazione leggera dopo un deep sleep, al posto di M5.begin().
void wakeInit();

// Tasto della ghiera che ha svegliato il dispositivo dal deep sleep.
enum WakeButton { WAKE_NONE, WAKE_UP, WAKE_DOWN };
WakeButton wakeButton();

// Pausa a basso consumo tra un'iterazione del loop e la successiva: dorme fino
// all'inizio del minuto successivo (light sleep o deep sleep, secondo config.h) e si
// sveglia prima per la ghiera laterale. Con `uiTimeoutMs` > 0 c'e' un'azione
// dell'interfaccia in sospeso: il light sleep dura al massimo quel tempo, il deep
// sleep viene rimandato.
void idleWait(uint32_t uiTimeoutMs);
