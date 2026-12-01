# PaperDesk per M5Paper

Mini stazione da scrivania per il tuo M5Paper (e-ink 4.7"). Un'unica schermata con una barra di stato in alto, il calendario e la citazione del giorno, più le pagine Notizie, Foto del giorno, Arte, Calendario annuale e Stato.

## Schermata

### Barra in alto
- **Ora** (RTC interno) nella barra in alto e **data completa** come titolo del calendario
- **Temperatura e umidità correnti** (sensore SHT30). La cifra decimale della temperatura è più piccola. Sotto ogni valore c'è il **grafico delle ultime 24 ore** (un campione ogni 30 minuti, linea con l'ultimo punto evidenziato e una riga verticale ogni 6 ore: 00, 06, 12, 18). Lo storico sta in memoria RTC (resta tra un minuto e l'altro) e viene salvato ogni ora in memoria NVS, quindi resta anche dopo un riavvio; i buchi (dispositivo spento) interrompono la linea
- **Previsione meteo di oggi**: icona (sereno, parzialmente nuvoloso, coperto, nebbia, pioggia, neve, temporale), temperatura massima e minima e probabilità di pioggia. Dati da [Open-Meteo](https://open-meteo.com/) (gratuito, senza chiave). La posizione si ricava dall'indirizzo IP (ipwho.is) all'avvio e quando cambiano le impostazioni di rete. La previsione si aggiorna ogni `WEATHER_REFRESH_HOURS` ore e dopo mezzanotte; l'ultima resta salvata in memoria
- **Batteria**: icona compatta in alto nel riquadro, con il livello di carica e un fulmine quando è in carica
- **Stato**: sotto la batteria, l'icona Wi-Fi (scura mentre il dispositivo è collegato, chiara e barrata se il WiFi non è configurato o l'ultima sincronizzazione è fallita) e l'**icona di sincronizzazione**: mentre si scarica un dato mostra quale (orologio, nuvola per il meteo, giornale per le notizie, fumetto per la citazione, cornice per la foto; solo con `SHOW_SYNC_PROGRESS` a 1, la foto sempre); a riposo un **segno di spunta** se è tutto sincronizzato, un triangolo di avviso se il WiFi non è configurato o l'ultima sincronizzazione dell'ora è fallita

### Calendario
Sotto il titolo con la data completa compare il nome della festività di oggi o, negli altri giorni, il santo del giorno. Il mese corrente (settimane da lunedì), più la settimana precedente e quella successiva in tono attenuato. Il giorno di oggi è cerchiato (il cerchio si sovrappone allo sfondo grigio se coincide con una festività) e le **festività italiane** hanno lo sfondo grigio: Capodanno, Epifania, Pasqua e Lunedì dell'Angelo (calcolate), 25 aprile, 1° maggio, 2 giugno, Ferragosto, 4 ottobre (San Francesco d'Assisi), Ognissanti, Immacolata, Natale e Santo Stefano.

### Fortune
La citazione del giorno della pagina <https://mad4j.github.io/fortune-js/>, con l'icona del sito (il fumetto con le virgolette) come watermark in basso a destra, dietro al testo. La pagina è generata da JavaScript, quindi il dispositivo scarica `quotes.json` (la prima volta e poi ricontrollato ogni `FORTUNE_REVALIDATE_DAYS` giorni, con il WiFi configurato), lo tiene in flash e sceglie ogni giorno la citazione con lo stesso algoritmo del sito (stesso seed = giorno UTC): si vede la stessa citazione della pagina. La citazione resta salvata in memoria, quindi si legge anche senza rete.

Grafica in toni di grigio, con riquadri dai bordi arrotondati.

### Pagine e notizie
Con la ghiera laterale si cambia pagina: **G37** va alla pagina precedente, **G39** alla successiva (Home → Notizie → Foto → Arte → Calendario → Stato → Home). Anche dal deep sleep: il tasto sveglia il dispositivo e cambia subito pagina (con un refresh completo dello schermo). La barra in alto resta uguale nelle pagine Home, Notizie e Stato.

La pagina **Notizie** mostra i titoli dell'ultimo feed RSS (di default [ANSA](https://www.ansa.it/sito/ansait_rss.xml), cambiabile con `NEWS_URL`), con l'ora dell'ultimo aggiornamento. Il feed si scarica ogni `NEWS_REFRESH_MIN` minuti (180) nella stessa connessione WiFi di ora, meteo e citazione, anche se la pagina non è aperta, ma non mentre è aperta una pagina a tutto schermo (Arte, Calendario): lì il WiFi non si accende per le notizie e lo scarico slitta al ritorno su Home o Notizie; se il download fallisce si riprova dopo 15 minuti. I titoli restano salvati in memoria e si leggono anche senza rete. Dopo `NEWS_PAGE_TIMEOUT_MIN` minuti dall'ultima pressione della ghiera si torna da soli alla Home. Sulla pagina Notizie lo schermo si aggiorna ogni minuto, anche di notte o con la batteria scarica, per rispettare il ritorno alla Home.

La pagina **Arte** mostra una composizione di arte generativa a tutto schermo, senza barra in alto. A ogni visita, e poi ogni `ART_REFRESH_MIN` minuti (15), si passa al successivo di sedici algoritmi, con un seme casuale (e, a volte, in negativo): campo di flusso (particelle che seguono un campo di rumore), cerchi impacchettati, tessere di Truchet, Mondrian ricorsivo, Spirografo, curve di livello, diagramma di Voronoi, onde interferenti, insieme di Julia, automi cellulari (regole di Wolfram), fillotassi (angolo aureo), albero frattale, armonografo, rilievi a righe sovrapposte, attrattore di Clifford e retino a punti. Linee, cerchi, bordi e confini tra le bande sono disegnati con antialiasing, sfumando tra i 16 grigi del pannello (fanno eccezione Mondrian e gli automi cellulari, fatti di soli quadrati allineati ai pixel). A differenza delle Notizie, la pagina non torna alla Home: resta aperta e si rigenera da sola. Non c'è la barra in alto, quindi nessun altro aggiornamento periodico dello schermo.

La pagina **Calendario** mostra l'intero anno a tutto schermo, in **verticale** (il dispositivo si legge ruotato: `CALENDAR_ROTATE_CW` sceglie il verso). I mesi sono in una griglia 3 × 5: nella prima casella l'anno, poi dicembre dell'anno prima e gennaio dell'anno dopo (attenuati, con il bordo chiaro) e i dodici mesi dell'anno. Il giorno di oggi è cerchiato e le festività italiane hanno lo sfondo grigio. Non si aggiorna e non torna alla Home: resta com'è finché non si cambia pagina con la ghiera (il giorno cerchiato e le festività si aggiornano a mezzanotte, con un solo refresh completo, e quando si rientra nella pagina).

La pagina **Foto** mostra a tutto schermo la [foto del giorno di National Geographic](https://www.nationalgeographic.com/photo-of-the-day), con il titolo e la fonte in una piccola etichetta in basso a sinistra, sopra l'immagine. Se la foto non copre tutto lo schermo, i margini prendono il grigio medio del suo bordo. **L'orientamento segue la foto**: le foto orizzontali si vedono a schermo orizzontale (960 × 540 al massimo), quelle verticali ruotando il dispositivo, come il calendario annuale (540 × 960 al massimo, verso scelto da `CALENDAR_ROTATE_CW`). Dalla pagina del sito si leggono l'indirizzo dell'immagine e il titolo; le proporzioni non sono dichiarate in modo affidabile, quindi si scarica prima una miniatura da 64 px per capire se la foto è verticale, poi l'immagine nella misura giusta, già ridimensionata dalla CDN con le proporzioni originali. È un JPEG progressivo, quindi si decodifica con [stb_image](https://github.com/nothings/stb) (`src/stb_image.h`, pubblico dominio), si stira il contrasto e la si porta a 16 grigi con dithering (Floyd-Steinberg). L'immagine resta salvata in flash (LittleFS) e il titolo in memoria: si vede anche senza rete e dopo un riavvio. Si scarica al primo avvio e poi una volta al giorno dopo le `PHOTO_UPDATE_HOUR` (14, ora locale), nella stessa connessione WiFi delle altre attività; come per le notizie, il download slitta se è aperta la pagina Arte o Calendario, mentre se è aperta la pagina Foto la nuova immagine compare da sola. Se il download fallisce si riprova dopo un'ora. Non si aggiorna e non torna alla Home.

La pagina **Stato** affianca alla barra in alto due colonne con lo stato del dispositivo: batteria (percentuale e tensione), alimentazione (in carica, a batteria o risparmio), rete WiFi e potenza del segnale dell'ultima connessione, memoria libera (heap e PSRAM), modalità di sonno, esito e prossimo aggiornamento di orologio, meteo e notizie, stato di citazione e foto, ogni quanti minuti si aggiorna lo schermo e la data di compilazione del firmware. In fondo, le **fonti** delle informazioni (orologio NTP, meteo e geolocalizzazione, notizie, citazione, foto), ricavate dagli indirizzi in `config.h`. Si ridisegna ogni minuto e dopo `NEWS_PAGE_TIMEOUT_MIN` minuti torna alla Home.

## Struttura del codice
- `src/main.cpp`: avvio, ciclo principale, gestione dei tasti
- `src/ui.cpp`, `src/panel_clock.cpp`: schermata e barra in alto; `src/calendar.cpp`: calendario del mese, calendario annuale e festività; `src/fortune_card.cpp`: riquadro della citazione
- `src/display.cpp`: canvas, font, primitive di disegno
- `src/sensor.cpp`: sensore; `src/history.cpp`: storico e grafico; `src/timekeeping.cpp`: RTC e NTP
- `src/fortune.cpp`: download e scelta della citazione; `src/news.cpp`, `src/news_card.cpp`: feed e pagina delle notizie; `src/art.cpp`: pagina Arte e algoritmi generativi; `src/photo.cpp`: foto del giorno (download, decodifica con `src/stb_image.h`, dithering, salvataggio e pagina Foto); `src/status_card.cpp`: pagina Stato; `src/psram_sink.h`: raccolta in PSRAM delle risposte HTTP; `src/weather.cpp`, `src/weather_icon.cpp`: previsione meteo e relative icone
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
- Con il WiFi configurato l'ora si sincronizza via NTP all'avvio e poi automaticamente ogni `CLOCK_SYNC_HOURS` ore (se fallisce, riprova dopo un'ora); durante la sincronizzazione compare l'icona dell'orologio se `SHOW_SYNC_PROGRESS` è 1. Senza WiFi viene usata l'ora di compilazione.
- `CLOCK_SYNC_HOURS`: ogni quante ore risincronizzare l'orologio.
- `BATTERY_CHARGING_MV` / `BATTERY_RISE_MV`: soglie per dedurre lo stato "in carica" dalla tensione.
- `TZ_INFO`: fuso orario (default Italia con ora legale).
- `TEMP_OFFSET`: correzione della temperatura (il sensore interno legge un po' alto).
- Risparmio energetico: `CPU_FREQ_MHZ` (frequenza CPU, default 80), `DEEP_SLEEP` (tra un minuto e l'altro l'ESP32 si spegne quasi del tutto e si risveglia da solo o con la ghiera laterale G37/G39; il tasto centrale non può svegliarlo, quindi per la configurazione WiFi premi un tasto della ghiera e, entro 8 secondi, tieni premuto il tasto centrale per 2 secondi), `LIGHT_SLEEP` (alternativa meno spinta, usata se `DEEP_SLEEP` è 0), `EPD_STANDBY` (controller e-ink in standby tra gli aggiornamenti). Sotto `LOW_BATTERY_PCT` e non in carica l'orologio si aggiorna ogni `LOW_BATTERY_REFRESH_MIN` minuti e si saltano sincronizzazione NTP, meteo e download della citazione. Se qualcosa non va, metti a `0` `DEEP_SLEEP`, `LIGHT_SLEEP` o `EPD_STANDBY`. Touch, SD e seriale sono tenuti spenti.
- Batteria: la percentuale deriva dalla tensione con una curva di scarica tipica delle LiPo (`BATTERY_CURVE` in `src/power.cpp`). Sotto `CRITICAL_BATTERY_PCT` (default 3, `0` la disattiva) e non in carica, per due minuti di fila, compare "Batteria scarica" e il dispositivo si spegne per non scaricare del tutto la cella; l'e-ink conserva l'avviso. Per riaccenderlo collega l'USB e premi l'interruttore. Il controllo parte dopo 5 minuti dall'accensione, il tempo di riconoscere la ricarica.
- Modalità notte: dalle `NIGHT_START_HOUR` alle `NIGHT_END_HOUR` lo schermo si aggiorna solo ogni `NIGHT_REFRESH_MIN` minuti (default 23–6, ogni 15; `0` la disattiva). `FULL_REFRESH_EVERY`: ogni quanti aggiornamenti fare il refresh completo anti-ombre.
- Rete: ora, citazione, meteo, notizie e foto, quando scadono insieme, usano un'unica connessione WiFi. Quando il WiFi si accende per un aggiornamento, nella stessa connessione si aggiornano anche orologio, meteo e notizie che scadrebbero entro `NET_BATCH_MIN` minuti (30), così non si riaccende poco dopo. Canale e BSSID dell'ultima connessione sono salvati per saltare la scansione; durante la connessione la CPU sale a `NET_CPU_FREQ_MHZ` e la potenza di trasmissione è `WIFI_TX_POWER` (se non basta si riprova alla massima). `SHOW_SYNC_PROGRESS` a `1` (default) mostra nella barra in alto l'icona del dato che si sta scaricando (un aggiornamento della barra per ogni dato); a `0` si aggiorna una sola volta alla fine.
- Il database delle citazioni è tenuto in flash (LittleFS): la citazione del giorno si sceglie senza rete e il sito si ricontrolla (con ETag) ogni `FORTUNE_REVALIDATE_DAYS` giorni.
- Il timer di risveglio del deep sleep viene calibrato da solo, per non restare svegli ad aspettare il cambio di minuto.
- `WEATHER_LAT` / `WEATHER_LON`: coordinate di riserva per il meteo (default Roma), usate finché la geolocalizzazione da IP non riesce; `WEATHER_REFRESH_HOURS`: ogni quante ore aggiornare la previsione (default 3, la previsione è quella del giorno). `FORTUNE_URL`: database delle citazioni.
- `NEWS_URL` / `NEWS_REFRESH_MIN` / `NEWS_PAGE_TIMEOUT_MIN`: feed RSS (UTF-8) della pagina Notizie, ogni quanti minuti scaricarlo e dopo quanti minuti le pagine Notizie e Stato tornano alla Home.
- `PHOTO_URL` / `PHOTO_UPDATE_HOUR`: pagina da cui si ricava la foto del giorno e ora locale dopo la quale si cerca quella nuova.

## Calibrazione della batteria
La percentuale è un'approssimazione: i valori di `BATTERY_CURVE` sono tipici, non misurati sul tuo esemplare. Se non ti convince (per esempio mostra 100% troppo a lungo o si spegne con carica residua):
1. In `src/power.cpp` aggiungi temporaneamente `Serial.begin(115200);` in `powerInit()` e `Serial.println(mv);` in `updateCharging()` (dopo `int mv = batteryMv();`), poi apri il monitor seriale (`pio device monitor`).
2. **Carica piena:** carica fino a spegnimento della ricarica, scollega l'USB e annota la tensione dopo qualche minuto. Se è molto diversa da 4350, aggiorna l'ultimo punto (100%) e rapporta gli altri.
3. **Carica vuota:** lascia scaricare (a batteria USB scollegata) fino all'avviso di batteria scarica e annota l'ultima tensione: è il punto 0%, oggi 3300 mV.
4. Con più letture a carica intermedia (ogni ora circa) adatta i punti intermedi, quindi rimuovi le righe di debug.
5. Aggiorna anche `BATTERY_CHARGING_MV` in `include/config.h` se, con l'USB collegato, la tensione supera sempre il valore attuale.

La batteria si legge a riposo: la tensione cala sotto carico (WiFi, aggiornamento dello schermo), quindi misura sempre a dispositivo in attesa.

## Note
- Il testo usa il font TrueType **Lato Bold** ([fonts/Lato-Bold.ttf](fonts/Lato-Bold.ttf), licenza SIL OFL in [fonts/OFL.txt](fonts/OFL.txt)), incorporato nel firmware tramite `board_build.embed_files`. È antialiasato: i bordi dei caratteri sfumano sui 16 livelli di grigio dell'e-ink, e gli accenti e il simbolo ° sono supportati. Se il font non si carica, l'app ripiega sul font a bitmap.
- L'e-ink si aggiorna in modo parziale per essere veloce; ogni `FULL_REFRESH_EVERY` aggiornamenti viene fatto un refresh completo per togliere le "ombre". Ogni minuto si ridisegna e si trasferisce allo schermo solo la barra in alto (ora, temperatura, umidità, meteo, batteria): calendario e citazione si ridisegnano al cambio di giorno, con una nuova citazione o dopo la configurazione WiFi. Dopo un risveglio dal deep sleep si creano solo i corpi del font usati dalla barra, così il ciclo del minuto è più breve e consuma meno.

## Idee per estenderlo
Indicatore di dati vecchi, impostazioni dal portale WiFi.
