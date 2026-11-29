#pragma once

#include <Arduino.h>

// Credenziali WiFi: salvate in NVS dalla configurazione sul dispositivo.
extern String wifiSsid;
extern String wifiPass;
extern bool wifiLinked;  // radio WiFi collegata alla rete (solo durante sincronizzazione e download)
extern int wifiLastRssi; // segnale (dBm) dell'ultima connessione riuscita; 0 = mai collegato

// Dato che si sta scaricando (icona di sincronizzazione nella barra in alto).
enum SyncTask { SYNC_NONE, SYNC_CLOCK, SYNC_WEATHER, SYNC_NEWS, SYNC_QUOTE, SYNC_PHOTO };
extern SyncTask syncTask;

void loadWifi();

// Collega il WiFi alla rete salvata; false se non ci riesce entro `timeoutMs`.
// Se e' gia' collegato (o dentro una WifiSession) non fa nulla.
bool wifiConnect(uint32_t timeoutMs = 15000);

// Scollega e spegne la radio. Dentro una WifiSession non fa nulla: la radio resta accesa
// fino alla fine della sessione.
void wifiOff();

// Un'unica connessione per piu' operazioni di rete (ora, citazione, meteo): il costruttore
// collega il WiFi (se `enable`), il distruttore lo spegne. Se la connessione non riesce,
// le wifiConnect() successive falliscono subito invece di riprovare ogni volta.
// Alza la frequenza della CPU per la durata della sessione.
class WifiSession {
 public:
  explicit WifiSession(bool enable = true);
  ~WifiSession();
  WifiSession(const WifiSession&) = delete;
  WifiSession& operator=(const WifiSession&) = delete;
  bool ok() const { return connected; }

 private:
  bool active;
  bool connected = false;
};
