#pragma once

#include <Arduino.h>

// Storico delle ultime 24 ore di temperatura e umidita': un campione ogni 30 minuti,
// tenuto in memoria RTC (sopravvive al deep sleep) e salvato ogni ora in NVS, cosi'
// resta anche dopo un riavvio completo.

enum HistoryKind { HISTORY_TEMP, HISTORY_HUM };

// Dopo un riavvio completo recupera lo storico salvato in NVS (storageBegin() prima).
void historyInit();

// Registra la lettura corrente del sensore se e' iniziata una nuova mezz'ora.
void historySample();

// Disegna il grafico nel rettangolo (x, y, w, h) sullo sfondo C_PANEL: linea delle ultime
// 24 ore con l'ultimo punto evidenziato e una riga ogni 6 ore (00, 06, 12, 18).
void historyDraw(HistoryKind kind, int x, int y, int w, int h);
