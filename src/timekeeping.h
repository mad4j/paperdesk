#pragma once

#include <M5EPD.h>
#include <time.h>

extern bool syncing;       // sincronizzazione NTP in corso
extern bool lastSyncOk;    // esito dell'ultima sincronizzazione
extern int32_t minutesToSync;  // minuti mancanti alla prossima sincronizzazione

// Imposta il fuso orario (serve anche dopo un deep sleep, che azzera l'ambiente).
void timekeepingInit();

void setRtcFromTm(const struct tm& ti);
void setRtcFromCompileTime();

// Collega il WiFi e imposta l'RTC via NTP. false se non riesce.
bool syncTimeNtp();

// Come syncTimeNtp(); se fallisce e l'RTC non e' plausibile usa l'ora di compilazione.
bool ensureTime();

// Sincronizzazione periodica: ogni CLOCK_SYNC_HOURS ore, oppure dopo un'ora
// se l'ultimo tentativo e' fallito.
void scheduleSync(bool ok);
bool syncDue();

// Numero progressivo del giorno locale corrente (calcolato a mezzogiorno per
// evitare errori dovuti al cambio dell'ora legale).
int32_t dayNumber();

// Giorno UTC corrente (giorni dall'epoca), come Date.now() / 86400000 in JavaScript.
int32_t utcDayNumber();

// true se l'RTC contiene una data credibile (sincronizzato o ora di compilazione).
bool rtcPlausible();
