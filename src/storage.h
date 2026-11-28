#pragma once

#include <Preferences.h>

// Memoria non volatile (NVS): credenziali WiFi, storico, citazione del giorno.
extern Preferences prefs;

void storageBegin();
