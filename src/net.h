#pragma once

#include <Arduino.h>

// Credenziali WiFi: salvate in NVS dalla configurazione sul dispositivo.
extern String wifiSsid;
extern String wifiPass;
extern bool wifiLinked;  // collegato alla rete (solo durante sincronizzazione e download)

void loadWifi();

// Collega il WiFi alla rete salvata; false se non ci riesce entro `timeoutMs`.
bool wifiConnect(uint32_t timeoutMs = 15000);

// Scollega e spegne la radio.
void wifiOff();
