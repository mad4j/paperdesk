#pragma once

#include <Arduino.h>

// Foto del giorno di National Geographic: l'immagine (ridotta a 16 grigi) sta in flash
// (LittleFS), titolo e indirizzo in NVS, quindi si vede anche senza rete e dopo un riavvio.
// La pagina Foto mostra l'immagine a tutto schermo con titolo e fonte in un'etichetta.

extern int32_t minutesToPhoto;  // minuti prima del prossimo tentativo di download

// Legge dalla NVS lo stato della foto salvata (richiede storageBegin()).
void photoInit();

// true se c'e' una foto salvata.
bool photoAvailable();

// true se la foto salvata e' stata controllata oggi.
bool photoIsToday();

// Titolo della foto salvata (vuoto se manca).
String photoTitle();

// true se va scaricata: manca, oppure oggi non e' ancora stata controllata e sono passate
// le PHOTO_UPDATE_HOUR.
bool photoDue();

// Legge la pagina del sito e, se la foto e' cambiata, la scarica, la riduce e la salva.
// Restituisce true se la foto salvata e' cambiata. Collega e scollega il WiFi da sola
// (o usa la WifiSession in corso).
bool photoRefresh();

// true se la foto salvata e' verticale: va disegnata sul canvas verticale (beginPortrait()).
bool photoIsPortrait();

// ---- Condivise con le altre pagine a immagine (pagina Pokemon) ----

class HTTPClient;
class WiFiClientSecure;

// Apre `url` (HTTPS senza verifica del certificato, redirect seguiti) e restituisce true se
// la risposta e' 200. Chi chiama deve poi fare http.end().
bool httpBeginGet(HTTPClient& http, WiFiClientSecure& client, const String& url);

// Porta a 16 grigi con dithering `gray` (`stride` e' la sua larghezza, `w` quella pari da
// salvare, `h` l'altezza) e la salva in flash (LittleFS) in `file`.
bool storeDitheredImage(const char* file, const uint8_t* gray, int stride, int w, int h);

// Disegna sul canvas di `cw` x `ch` pixel l'immagine salvata con storeDitheredImage(),
// centrata o con il bordo superiore a `top` (se >= 0). Con `fillMargins` i margini prendono
// il grigio medio del bordo dell'immagine. Restituisce false se manca o non e' valida.
bool drawStoredImage(const char* file, int cw, int ch, int top, bool fillMargins);
