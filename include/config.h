#pragma once

// Il WiFi non si imposta qui: si configura dal dispositivo (tasto centrale premuto 2 s)
// e le credenziali restano salvate in memoria sul M5Paper.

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

// ---------- Risparmio energetico ----------
// Frequenza della CPU in MHz (minimo 80, richiesto dal WiFi). Default ESP32: 240.
#define CPU_FREQ_MHZ 80

// 1 = deep sleep tra un minuto e l'altro: l'ESP32 si spegne quasi del tutto e si
// risveglia da solo al minuto successivo o con la ghiera laterale (G37 / G39). Lo
// stato e' conservato in memoria RTC. Ha la precedenza su LIGHT_SLEEP. Il tasto
// centrale non puo' svegliare: per la configurazione WiFi si sveglia con la ghiera
// e poi si tiene premuto il tasto centrale.
#define DEEP_SLEEP 1

// 1 = alternativa al deep sleep, meno spinta: tra un minuto e l'altro l'ESP32 dorme
// (light sleep) e si sveglia da solo o con un tasto qualsiasi.
#define LIGHT_SLEEP 1

// 1 = il controller e-ink (IT8951) resta in standby tra un aggiornamento e l'altro.
#define EPD_STANDBY 1

// Sotto questa percentuale (e non in carica) si riduce il consumo: lo schermo si
// aggiorna ogni LOW_BATTERY_REFRESH_MIN minuti e si salta la sincronizzazione NTP.
#define LOW_BATTERY_PCT 15
#define LOW_BATTERY_REFRESH_MIN 5

// ---------- Pannelli ----------
// Si cambia pannello con la ghiera laterale (G37 = precedente, G39 = successivo). I
// puntini in fondo allo schermo compaiono al cambio e scompaiono dopo BULLETS_HIDE_MS
// millisecondi.
#define BULLETS_HIDE_MS 3000

// Pannello "Fortune": citazione del giorno. L'indirizzo e' il database delle citazioni
// del sito https://mad4j.github.io/fortune-js/; la scelta del giorno usa lo stesso
// algoritmo del sito, quindi si vede la stessa citazione.
#define FORTUNE_URL "https://mad4j.github.io/fortune-js/quotes.json"

// ---------- Meteo ----------
// La posizione per la previsione si ricava dall'indirizzo IP (ipwho.is) all'avvio e
// quando cambiano le impostazioni di rete. Queste coordinate (default: Roma) valgono
// finche' la geolocalizzazione non riesce. La previsione si aggiorna ogni
// WEATHER_REFRESH_HOURS ore e comunque a mezzanotte.
#define WEATHER_LAT 41.9028
#define WEATHER_LON 12.4964
#define WEATHER_REFRESH_HOURS 6

// ---------- Grafici ----------
// Un campione ogni SAMPLE_INTERVAL_MIN minuti (deve dividere 60).
// I grafici a barre mostrano la media oraria di oggi e di ieri.
#define SAMPLE_INTERVAL_MIN 10
