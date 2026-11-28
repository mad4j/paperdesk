#pragma once

#include <Arduino.h>

// Previsione di oggi come codice meteo WMO (0 sereno ... 99 temporale); -1 = sconosciuta.
extern int weatherCode;
// Temperature minima e massima di oggi (gradi arrotondati) e probabilita' di pioggia (%).
// WEATHER_TEMP_UNKNOWN / -1 = sconosciute.
constexpr int WEATHER_TEMP_UNKNOWN = 1000;
extern int weatherTempMax;
extern int weatherTempMin;
extern int weatherRainPct;
extern int32_t minutesToWeather;  // minuti prima del prossimo aggiornamento

// Legge dalla NVS l'ultima previsione salvata (richiede storageBegin()).
void weatherInit();

bool weatherDue();

// La posizione va ricavata di nuovo (avvio o cambio delle impostazioni di rete):
// la prossima previsione parte subito e rifa' la geolocalizzazione dall'IP.
void weatherLocationChanged();

// Scarica la previsione di oggi. In caso di errore riprova dopo un'ora.
// Collega e scollega il WiFi da sola.
bool weatherRefresh();

// Disegna l'icona della previsione centrata in (cx, cy), circa 48 px.
void drawWeatherIcon(int cx, int cy, int code, uint8_t color);
