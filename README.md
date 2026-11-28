# PaperDesk per M5Paper

Mini stazione da scrivania per il tuo M5Paper (e-ink 4.7", touch). Una sola schermata mostra:

- **Ora e data** (RTC interno)
- **Temperatura e umidità correnti** (sensore SHT30)
- **Grafici a barre** di temperatura e umidità: asse X = ore del giorno (0-24), per ogni ora la media di **ieri** (grigio chiaro) e di **oggi** (grigio scuro, l'ora corrente è la più scura), affiancate così non si sovrappongono. L'asse Y si adatta ai dati
- Grafica in toni di grigio, con riquadri dai bordi arrotondati
- **Livello della batteria**, con un fulmine quando è in carica
- **Pannello di stato** in alto a destra: icona Wi-Fi (scura mentre il dispositivo è collegato, chiara e barrata se il WiFi non è configurato o l'ultima sincronizzazione è fallita) e, sotto, l'icona di sincronizzazione dell'orologio, visibile solo mentre sincronizza

Lo storico è un campione ogni 10 minuti e viene salvato in memoria ogni ora, quindi sopravvive a un riavvio. A mezzanotte "oggi" diventa "ieri".

## Come caricarlo

### Con PlatformIO (consigliato)
1. Installa [PlatformIO](https://platformio.org/) (estensione VS Code o CLI).
2. Apri questa cartella, collega il M5Paper via USB-C.
3. `pio run -t upload` (oppure il pulsante *Upload* di VS Code).
4. Se la porta non viene trovata, accendi il M5Paper con l'interruttore laterale e riprova.

### Con Arduino IDE
Installa il pacchetto schede **M5Stack** e la libreria **M5EPD**, scegli la scheda **M5Paper**, copia `src/main.cpp` come sketch `.ino` e `include/config.h` nella stessa cartella dello sketch.

## Configurazione (`include/config.h`)
- **Configurazione WiFi sul dispositivo:** tieni premuto il tasto centrale per 2 secondi (al primo avvio senza credenziali si apre da sola, una volta). Il M5Paper crea la rete `PaperDesk` con una password casuale mostrata sullo schermo (c'è anche un QR code per collegarsi dal telefono): si apre la pagina di configurazione (o vai su `192.168.4.1`), scegli la tua rete e inserisci la password. Le credenziali restano salvate in memoria anche dopo un riavvio; dalla stessa pagina si può dimenticare la rete. Dopo 5 minuti senza azioni, o premendo il tasto centrale, la configurazione si chiude.
- Con il WiFi configurato l'ora si sincronizza via NTP all'avvio e poi automaticamente ogni `CLOCK_SYNC_HOURS` ore (se fallisce, riprova dopo un'ora); durante la sincronizzazione compare un'icona nel riquadro dell'orologio. Senza WiFi viene usata l'ora di compilazione.
- `CLOCK_SYNC_HOURS`: ogni quante ore risincronizzare l'orologio.
- `BATTERY_CHARGING_MV` / `BATTERY_RISE_MV`: soglie per dedurre lo stato "in carica" dalla tensione.
- `TZ_INFO`: fuso orario (default Italia con ora legale).
- `TEMP_OFFSET`: correzione della temperatura (il sensore interno legge un po' alto).
- `SAMPLE_INTERVAL_MIN`: intervallo tra i campioni dei grafici (deve dividere 60).
- Risparmio energetico: `CPU_FREQ_MHZ` (frequenza CPU, default 80), `DEEP_SLEEP` (tra un minuto e l'altro l'ESP32 si spegne quasi del tutto e si risveglia da solo, o con il tasto centrale; per la configurazione WiFi tieni premuto il tasto centrale ~3 s dopo il risveglio), `LIGHT_SLEEP` (alternativa meno spinta, usata se `DEEP_SLEEP` è 0), `EPD_STANDBY` (controller e-ink in standby tra gli aggiornamenti). Sotto `LOW_BATTERY_PCT` e non in carica lo schermo si aggiorna ogni `LOW_BATTERY_REFRESH_MIN` minuti e la sincronizzazione NTP viene saltata. Se qualcosa non va, metti a `0` `DEEP_SLEEP`, `LIGHT_SLEEP` o `EPD_STANDBY`. Tocco, SD e seriale sono tenuti spenti.

## Note
- Il testo usa il font TrueType **Lato Bold** ([fonts/Lato-Bold.ttf](fonts/Lato-Bold.ttf), licenza SIL OFL in [fonts/OFL.txt](fonts/OFL.txt)), incorporato nel firmware tramite `board_build.embed_files`. È antialiasato: i bordi dei caratteri sfumano sui 16 livelli di grigio dell'e-ink, e gli accenti e il simbolo ° sono supportati. Se il font non si carica, l'app ripiega sul font a bitmap.
- L'e-ink si aggiorna in modo parziale per essere veloce; ogni 15 aggiornamenti viene fatto un refresh completo per togliere le "ombre".

## Idee per estenderlo
Meteo via API.
