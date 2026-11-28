#pragma once

#include <Arduino.h>
#include "config.h"

// Un campione ogni SAMPLE_INTERVAL_MIN minuti (deve dividere 60).
static_assert(60 % SAMPLE_INTERVAL_MIN == 0, "SAMPLE_INTERVAL_MIN deve dividere 60");
constexpr int SLOTS = 1440 / SAMPLE_INTERVAL_MIN;
constexpr int16_t NO_DATA = INT16_MIN;

// Valori in decimi di grado / di %, indicizzati per fascia oraria del giorno.
struct History {
  int32_t day;  // giorno a cui si riferiscono i dati "oggi"
  int16_t temp[SLOTS], tempPrev[SLOTS];
  int16_t hum[SLOTS], humPrev[SLOTS];
};

extern History hist;
extern float curTemp;
extern float curHum;

void readSensor();

// Legge lo storico salvato in NVS (richiede storageBegin()).
void loadHistory();

// Al cambio giorno "oggi" diventa "ieri"; se mancano dati di ieri resta vuoto.
void checkDayRollover();

// Fascia oraria corrente (indice in hist.temp / hist.hum).
int currentSlot();

// true se la fascia corrente non e' ancora stata registrata.
bool sampleDue();

// Registra temperatura e umidita' correnti nella fascia corrente.
void recordSample();

// Media oraria di una serie (24 valori); NAN se nell'ora non ci sono campioni.
void hourlyAverage(const int16_t* data, float* out);
