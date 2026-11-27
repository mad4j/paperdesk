#pragma once

// ---------- WiFi (opzionale, serve solo per sincronizzare l'ora via NTP) ----------
// Di norma si configura dal dispositivo (tasto centrale premuto 2 s). Le credenziali
// qui sotto, in include/secrets.h (non versionato, vedi secrets.example.h), sono solo
// un valore iniziale usato finche' non si salva una rete dal dispositivo.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASS ""
#endif

// Fuso orario POSIX (default: Italia, ora legale automatica)
#define TZ_INFO "CET-1CEST,M3.5.0,M10.5.0/3"

// Ogni quante ore risincronizzare l'orologio via NTP (all'avvio avviene sempre).
#define CLOCK_SYNC_HOURS 24

// ---------- Sensore ----------
// Il sensore SHT30 interno tende a leggere un po' "caldo": correggi qui (gradi C).
#define TEMP_OFFSET (-1.0f)

// ---------- Batteria ----------
// Lo stato "in carica" e' dedotto dalla tensione (mV): in carica se supera
// BATTERY_CHARGING_MV oppure se sale di almeno BATTERY_RISE_MV in ~5 minuti.
#define BATTERY_CHARGING_MV 4250
#define BATTERY_RISE_MV 20

// ---------- Grafici ----------
// Un campione ogni SAMPLE_INTERVAL_MIN minuti (deve dividere 60).
// I grafici a barre mostrano la media oraria di oggi e di ieri.
#define SAMPLE_INTERVAL_MIN 10
