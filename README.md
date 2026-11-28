# PaperDesk per M5Paper

Mini stazione da scrivania per il tuo M5Paper (e-ink 4.7"). Un'unica schermata con una barra di stato in alto, il calendario e la citazione del giorno.

## Schermata

### Barra in alto
- **Ora** (RTC interno) nella barra in alto e **data completa** come titolo del calendario
- **Temperatura e umidità correnti** (sensore SHT30; non si tiene storico). La cifra decimale della temperatura è più piccola
- **Previsione meteo di oggi**: icona (sereno, parzialmente nuvoloso, coperto, nebbia, pioggia, neve, temporale). Dati da [Open-Meteo](https://open-meteo.com/) (gratuito, senza chiave). La posizione si ricava dall'indirizzo IP (ipwho.is) all'avvio e quando cambiano le impostazioni di rete. La previsione si aggiorna ogni `WEATHER_REFRESH_HOURS` ore e dopo mezzanotte; l'ultima resta salvata in memoria
- **Batteria**: icona compatta in alto nel riquadro, con il livello di carica e un fulmine quando è in carica
- **Stato**: sotto la batteria, l'icona Wi-Fi (scura mentre il dispositivo è collegato, chiara e barrata se il WiFi non è configurato o l'ultima sincronizzazione è fallita) e l'icona di un orologio, sempre visibile: scura mentre l'ora si sincronizza, chiara altrimenti

### Calendario
Il mese corrente (settimane da lunedì), più la settimana precedente e quella successiva in tono attenuato. Il giorno di oggi è cerchiato (il cerchio si sovrappone allo sfondo grigio se coincide con una festività) e le **festività italiane** hanno lo sfondo grigio: Capodanno, Epifania, Pasqua e Lunedì dell'Angelo (calcolate), 25 aprile, 1° maggio, 2 giugno, Ferragosto, Ognissanti, Immacolata, Natale e Santo Stefano.

### Fortune
La citazione del giorno della pagina <https://mad4j.github.io/fortune-js/>, con l'icona del sito (il fumetto con le virgolette) come watermark in basso a destra, dietro al testo. La pagina è generata da JavaScript, quindi il dispositivo scarica `quotes.json` (una volta al giorno, con il WiFi configurato) e sceglie la citazione con lo stesso algoritmo del sito (stesso seed = giorno UTC): si vede la stessa citazione della pagina. La citazione resta salvata in memoria, quindi si legge anche senza rete.

Grafica in toni di grigio, con riquadri dai bordi arrotondati.

## Struttura del codice
- `src/main.cpp`: avvio, ciclo principale, gestione dei tasti
- `src/ui.cpp`, `src/panel_clock.cpp`: schermata e barra in alto; `src/calendar.cpp`: calendario e festività; `src/fortune_card.cpp`: riquadro della citazione
- `src/display.cpp`: canvas, font, primitive di disegno
- `src/sensor.cpp`: sensore; `src/timekeeping.cpp`: RTC e NTP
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
- Risparmio energetico: `CPU_FREQ_MHZ` (frequenza CPU, default 80), `DEEP_SLEEP` (tra un minuto e l'altro l'ESP32 si spegne quasi del tutto e si risveglia da solo o con la ghiera laterale G37/G39; il tasto centrale non può svegliarlo, quindi per la configurazione WiFi premi un tasto della ghiera e, entro 8 secondi, tieni premuto il tasto centrale per 2 secondi), `LIGHT_SLEEP` (alternativa meno spinta, usata se `DEEP_SLEEP` è 0), `EPD_STANDBY` (controller e-ink in standby tra gli aggiornamenti). Sotto `LOW_BATTERY_PCT` e non in carica l'orologio si aggiorna ogni `LOW_BATTERY_REFRESH_MIN` minuti e si saltano sincronizzazione NTP, meteo e download della citazione. Se qualcosa non va, metti a `0` `DEEP_SLEEP`, `LIGHT_SLEEP` o `EPD_STANDBY`. Touch, SD e seriale sono tenuti spenti.
- `WEATHER_LAT` / `WEATHER_LON`: coordinate di riserva per il meteo (default Roma), usate finché la geolocalizzazione da IP non riesce; `WEATHER_REFRESH_HOURS`: ogni quante ore aggiornare la previsione. `FORTUNE_URL`: database delle citazioni.

## Note
- Il testo usa il font TrueType **Lato Bold** ([fonts/Lato-Bold.ttf](fonts/Lato-Bold.ttf), licenza SIL OFL in [fonts/OFL.txt](fonts/OFL.txt)), incorporato nel firmware tramite `board_build.embed_files`. È antialiasato: i bordi dei caratteri sfumano sui 16 livelli di grigio dell'e-ink, e gli accenti e il simbolo ° sono supportati. Se il font non si carica, l'app ripiega sul font a bitmap.
- L'e-ink si aggiorna in modo parziale per essere veloce; ogni 15 aggiornamenti viene fatto un refresh completo per togliere le "ombre".

## Idee per estenderlo
Nome della festività del giorno sotto il calendario, temperature minima e massima nel riquadro meteo.
