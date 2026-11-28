# PaperDesk per M5Paper

Mini stazione da scrivania per il tuo M5Paper (e-ink 4.7"). Ha due pannelli: **Orologio** e **Fortune**.

## Pannelli
Si passa da un pannello all'altro con la **ghiera laterale**: G37 (su) = precedente, G39 (giù) = successivo. In fondo allo schermo compaiono dei puntini che indicano il pannello corrente e scompaiono dopo qualche secondo (`BULLETS_HIDE_MS`).

### Orologio
- **Ora e data** (RTC interno)
- **Temperatura e umidità correnti** (sensore SHT30)
- **Grafici a barre** di temperatura e umidità: asse X = ore del giorno (0-24), per ogni ora la media di **ieri** (grigio chiaro) e di **oggi** (grigio scuro, l'ora corrente è la più scura), affiancate così non si sovrappongono. L'asse Y si adatta ai dati
- Grafica in toni di grigio, con riquadri dai bordi arrotondati
- **Previsione meteo di oggi**: icona (sereno, parzialmente nuvoloso, coperto, nebbia, pioggia, neve, temporale) nella barra in alto, tra umidità e batteria. Dati da [Open-Meteo](https://open-meteo.com/) (gratuito, senza chiave). La posizione si ricava dall'indirizzo IP (ipwho.is) all'avvio e quando cambiano le impostazioni di rete. La previsione si aggiorna ogni `WEATHER_REFRESH_HOURS` ore e dopo mezzanotte; l'ultima resta salvata in memoria
- **Batteria**: icona compatta con il livello di carica e la percentuale, con un fulmine quando è in carica
- **Stato** in alto a destra: icona Wi-Fi (scura mentre il dispositivo è collegato, chiara e barrata se il WiFi non è configurato o l'ultima sincronizzazione è fallita) e, sotto, l'icona di un orologio, visibile solo mentre l'ora si sincronizza

Lo storico è un campione ogni 10 minuti e viene salvato in memoria ogni ora, quindi sopravvive a un riavvio. A mezzanotte "oggi" diventa "ieri".

### Fortune
La citazione del giorno della pagina <https://mad4j.github.io/fortune-js/>, con l'icona del sito (il fumetto con le virgolette) come watermark in basso a destra, dietro al testo. La pagina è generata da JavaScript, quindi il dispositivo scarica `quotes.json` (una volta al giorno, con il WiFi configurato) e sceglie la citazione con lo stesso algoritmo del sito (stesso seed = giorno UTC): si vede la stessa citazione della pagina. La citazione resta salvata in memoria, quindi si legge anche senza rete.

## Struttura del codice
- `src/main.cpp`: avvio, ciclo principale, gestione dei tasti
- `src/ui.cpp`, `src/panel_clock.cpp`, `src/panel_fortune.cpp`: pannelli e puntini
- `src/display.cpp`: canvas, font, primitive di disegno
- `src/history.cpp`: sensore e storico; `src/timekeeping.cpp`: RTC e NTP
- `src/fortune.cpp`: download e scelta della citazione; `src/weather.cpp`, `src/weather_icon.cpp`: previsione meteo e relative icone
- `src/watermark_data.h`: icona del sito per il watermark, generata da `tools/make_watermark.py` (Pillow)
- `src/net.cpp`, `src/wifi_setup.cpp`: WiFi e configurazione dal dispositivo
- `src/power.cpp`: batteria e sonno; `src/storage.cpp`: memoria NVS

## Come caricarlo

### Con PlatformIO (consigliato)
1. Installa [PlatformIO](https://platformio.org/) (estensione VS Code o CLI).
2. Apri questa cartella, collega il M5Paper via USB-C.
3. `pio run -t upload` (oppure il pulsante *Upload* di VS Code).
4. Se la porta non viene trovata, accendi il M5Paper con l'interruttore laterale e riprova.

### Con Arduino IDE
Installa il pacchetto schede **M5Stack** e la libreria **M5EPD**, scegli la scheda **M5Paper** e copia i file di `src/` e `include/config.h` nella cartella dello sketch (il progetto è pensato per PlatformIO: con Arduino IDE rinomina `main.cpp` in `.ino`).

## Configurazione (`include/config.h`)
- **Configurazione WiFi sul dispositivo:** tieni premuto il tasto centrale per 2 secondi (al primo avvio senza credenziali si apre da sola, una volta). Il M5Paper crea la rete `PaperDesk` con una password casuale mostrata sullo schermo (c'è anche un QR code per collegarsi dal telefono): si apre la pagina di configurazione (o vai su `192.168.4.1`), scegli la tua rete e inserisci la password. Le credenziali restano salvate in memoria anche dopo un riavvio; dalla stessa pagina si può dimenticare la rete. Dopo 5 minuti senza azioni, o premendo il tasto centrale, la configurazione si chiude.
- Con il WiFi configurato l'ora si sincronizza via NTP all'avvio e poi automaticamente ogni `CLOCK_SYNC_HOURS` ore (se fallisce, riprova dopo un'ora); durante la sincronizzazione compare un'icona nel riquadro dell'orologio. Senza WiFi viene usata l'ora di compilazione.
- `CLOCK_SYNC_HOURS`: ogni quante ore risincronizzare l'orologio.
- `BATTERY_CHARGING_MV` / `BATTERY_RISE_MV`: soglie per dedurre lo stato "in carica" dalla tensione.
- `TZ_INFO`: fuso orario (default Italia con ora legale).
- `TEMP_OFFSET`: correzione della temperatura (il sensore interno legge un po' alto).
- `SAMPLE_INTERVAL_MIN`: intervallo tra i campioni dei grafici (deve dividere 60).
- Risparmio energetico: `CPU_FREQ_MHZ` (frequenza CPU, default 80), `DEEP_SLEEP` (tra un minuto e l'altro l'ESP32 si spegne quasi del tutto e si risveglia da solo o con la ghiera laterale; il tasto centrale non può svegliarlo, quindi per la configurazione WiFi sveglia con la ghiera e tieni premuto il tasto centrale ~3 s), `LIGHT_SLEEP` (alternativa meno spinta, usata se `DEEP_SLEEP` è 0), `EPD_STANDBY` (controller e-ink in standby tra gli aggiornamenti). Sotto `LOW_BATTERY_PCT` e non in carica l'orologio si aggiorna ogni `LOW_BATTERY_REFRESH_MIN` minuti e si saltano sincronizzazione NTP e download della citazione. Se qualcosa non va, metti a `0` `DEEP_SLEEP`, `LIGHT_SLEEP` o `EPD_STANDBY`. Touch, SD e seriale sono tenuti spenti.
- `WEATHER_LAT` / `WEATHER_LON`: coordinate di riserva per il meteo (default Roma), usate finché la geolocalizzazione da IP non riesce; `WEATHER_REFRESH_HOURS`: ogni quante ore aggiornare la previsione.
- `BULLETS_HIDE_MS`: dopo quanti millisecondi scompaiono i puntini dei pannelli. `FORTUNE_URL`: database delle citazioni.

## Note
- Il testo usa il font TrueType **Lato Bold** ([fonts/Lato-Bold.ttf](fonts/Lato-Bold.ttf), licenza SIL OFL in [fonts/OFL.txt](fonts/OFL.txt)), incorporato nel firmware tramite `board_build.embed_files`. È antialiasato: i bordi dei caratteri sfumano sui 16 livelli di grigio dell'e-ink, e gli accenti e il simbolo ° sono supportati. Se il font non si carica, l'app ripiega sul font a bitmap.
- L'e-ink si aggiorna in modo parziale per essere veloce; ogni 15 aggiornamenti viene fatto un refresh completo per togliere le "ombre".

## Idee per estenderlo
Meteo via API.
