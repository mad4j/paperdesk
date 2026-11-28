#pragma once

#include <Arduino.h>

// Configurazione WiFi dal dispositivo: il M5Paper crea una rete propria (con
// password casuale mostrata sullo schermo, anche come QR) e una pagina web in cui
// scegliere la rete di casa. Le credenziali vanno in NVS. Il tasto centrale annulla.
// Restituisce true se l'utente ha salvato (o rimosso) la rete.
bool runWifiSetup(uint32_t timeoutMs = 5UL * 60 * 1000);
