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
// Durante la carica il livello mostrato si stima: ultimo valore a riposo piu' questa
// percentuale per ora di carica (la tensione misurata in carica non e' attendibile).
#define BATTERY_CHARGE_PCT_PER_HOUR 40

// ---------- Risparmio energetico ----------
// Frequenza della CPU in MHz (minimo 80, richiesto dal WiFi). Default ESP32: 240.
#define CPU_FREQ_MHZ 80

// 1 = deep sleep tra un minuto e l'altro: l'ESP32 si spegne quasi del tutto e si
// risveglia da solo al minuto successivo o con la ghiera laterale (G37 / G39). Lo
// stato e' conservato in memoria RTC. Ha la precedenza su LIGHT_SLEEP. Il tasto
// centrale non puo' svegliare: per la configurazione WiFi si sveglia con la ghiera
// e, entro pochi secondi, si tiene premuto il tasto centrale.
#define DEEP_SLEEP 1

// 1 = alternativa al deep sleep, meno spinta: tra un minuto e l'altro l'ESP32 dorme
// (light sleep) e si sveglia da solo o con un tasto qualsiasi.
#define LIGHT_SLEEP 1

// 1 = il controller e-ink (IT8951) resta in standby tra un aggiornamento e l'altro.
#define EPD_STANDBY 1

// Sotto questa percentuale (e non in carica) si riduce il consumo: lo schermo si
// aggiorna ogni LOW_BATTERY_REFRESH_MIN minuti e si salta la sincronizzazione NTP.
#define LOW_BATTERY_PCT 30
#define LOW_BATTERY_REFRESH_MIN 5

// Sotto questa percentuale (e non in carica) compare un avviso e il dispositivo si spegne,
// per non scaricare del tutto la batteria (0 = disattivata). Va ricaricato per riaccenderlo.
#define CRITICAL_BATTERY_PCT 3

// Modalita' notte: dalle NIGHT_START_HOUR alle NIGHT_END_HOUR lo schermo si aggiorna solo
// ogni NIGHT_REFRESH_MIN minuti (0 = disattivata). Conviene un divisore di 60 che
// divida anche gli orari di inizio e fine, cosi' si cambia modalita' a un aggiornamento.
#define NIGHT_START_HOUR 23
#define NIGHT_END_HOUR 6
#define NIGHT_REFRESH_MIN 15

// Ogni quanti aggiornamenti fare un refresh completo (GC16) invece di quello parziale
// (GL16) per togliere le "ombre". Un valore alto consuma meno e sfarfalla meno, ma su
// questo dispositivo gli aggiornamenti parziali lasciavano fasce orizzontali sfalsate di
// circa 1 px: con 1 ogni aggiornamento e' un GC16 e il difetto non compare.
#define FULL_REFRESH_EVERY 1

// Durante le connessioni la CPU sale a questa frequenza (MHz): l'handshake TLS finisce
// prima e la radio resta accesa meno a lungo. Poi torna a CPU_FREQ_MHZ.
#define NET_CPU_FREQ_MHZ 160

// Potenza di trasmissione del WiFi. Se la connessione con questa potenza non riesce si
// riprova subito alla massima. Valori: WIFI_POWER_19_5dBm ... WIFI_POWER_2dBm.
#define WIFI_TX_POWER WIFI_POWER_13dBm

// 1 = durante la sincronizzazione si aggiorna la barra in alto per mostrare quale dato si
// sta scaricando (orologio, meteo, notizie, citazione, foto): un aggiornamento dello schermo
// per ogni dato (ognuno costa corrente). 0 = si aggiorna una sola volta alla fine (fa
// eccezione la foto, il cui download e' lungo).
#define SHOW_SYNC_PROGRESS 1

// Quando il WiFi si accende per un aggiornamento, si aggiornano nella stessa connessione
// anche orologio, meteo e notizie che scadrebbero entro questi minuti.
#define NET_BATCH_MIN 30

// ---------- Fortune ----------
// Citazione del giorno. L'indirizzo e' il database delle citazioni del sito
// https://mad4j.github.io/fortune-js/; la scelta del giorno usa lo stesso algoritmo
// del sito, quindi si vede la stessa citazione.
#define FORTUNE_URL "https://mad4j.github.io/fortune-js/quotes.json"

// Il database si tiene in memoria flash: la citazione del giorno si sceglie senza rete e
// ogni FORTUNE_REVALIDATE_DAYS giorni si controlla (con ETag) se il sito e' cambiato.
#define FORTUNE_REVALIDATE_DAYS 7

// ---------- Meteo ----------
// La posizione per la previsione si ricava dall'indirizzo IP (ipwho.is) all'avvio e
// quando cambiano le impostazioni di rete. Queste coordinate (default: Roma) valgono
// finche' la geolocalizzazione non riesce. La previsione e' quella del giorno: si
// aggiorna ogni WEATHER_REFRESH_HOURS ore e comunque a mezzanotte.
#define WEATHER_LAT 41.9028
#define WEATHER_LON 12.4964
#define WEATHER_REFRESH_HOURS 3

// ---------- Notizie ----------
// Seconda pagina, raggiungibile con la ghiera laterale (G37 / G39), a tutto schermo e in
// verticale: la parola del giorno e i titoli di un feed RSS (UTF-8), scaricati ogni
// NEWS_REFRESH_MIN minuti. Non ha la barra in alto, resta aperta e si ridisegna solo
// quando arrivano dati nuovi: tra un aggiornamento e l'altro il dispositivo si sveglia
// ogni NEWS_WAKE_MIN minuti (un divisore di 60) solo per sensore e timer. Dopo
// NEWS_PAGE_TIMEOUT_MIN minuti senza usare la ghiera la pagina Stato torna alla Home.
#define NEWS_URL "https://www.ansa.it/sito/ansait_rss.xml"
#define NEWS_REFRESH_MIN 180
#define NEWS_WAKE_MIN 30
#define NEWS_PAGE_TIMEOUT_MIN 5

// Parola del giorno della pagina Notizie: si legge dalla pagina del sito (parola,
// significato ed esempio) una volta al giorno, dopo la mezzanotte.
#define WORD_URL "https://unaparolaalgiorno.it/"

// ---------- Arte ----------
// Terza pagina, a tutto schermo: una composizione generativa che resta sulla pagina
// (non torna alla Home) e viene rigenerata ogni ART_REFRESH_MIN minuti.
#define ART_REFRESH_MIN 15

// ---------- Calendario annuale ----------
// Quarta pagina, a tutto schermo e in verticale: tutti i mesi dell'anno piu' dicembre
// dell'anno prima e gennaio dell'anno dopo (attenuati). Non si aggiorna e non torna alla
// Home. 1 = si legge ruotando il dispositivo in senso orario; 0 = in senso antiorario.
#define CALENDAR_ROTATE_CW 1

// ---------- Carta Pokemon ----------
// Pagina a tutto schermo e in verticale (come il calendario annuale: CALENDAR_ROTATE_CW sceglie
// il verso): a ogni visita si scarica una carta Pokemon casuale dall'API di TCGdex (immagine,
// nome, serie, numero, rarita' e quotazione Cardmarket in euro (se disponibile); l'indirizzo restituisce una carta a caso. Resta sulla
// pagina senza tornare alla Home.
#define POKEMON_URL "https://api.tcgdex.net/v2/en/random/card"

// ---------- Foto del giorno ----------
// Pagina a tutto schermo con la foto del giorno di National Geographic (dalla pagina
// PHOTO_URL si legge l'immagine di anteprima), ridotta a 16 grigi e salvata in flash.
// Si scarica al primo avvio e poi una volta al giorno, dopo le PHOTO_UPDATE_HOUR (ora
// locale: il sito pubblica la nuova foto nel pomeriggio italiano). Non torna alla Home.
#define PHOTO_URL "https://www.nationalgeographic.com/photo-of-the-day"
#define PHOTO_UPDATE_HOUR 14
