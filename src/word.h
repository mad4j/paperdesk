#pragma once

#include <Arduino.h>

// Parola del giorno (salvata in NVS, quindi disponibile anche senza rete e dopo un riavvio).
// Si ricava dalla pagina WORD_URL: parola, significato ed esempio.

extern int32_t minutesToWord;  // minuti prima del prossimo tentativo dopo un errore

// true se manca la parola di oggi e si puo' scaricare.
bool wordDue();

// Scarica la parola di oggi. Restituisce true se e' cambiato qualcosa da mostrare. Se non
// riesce (o il sito non ha ancora pubblicato la nuova parola) riprova tra poco. Collega e
// scollega il WiFi da sola (o usa la WifiSession in corso).
bool wordRefresh();

bool wordAvailable();
const String& wordText();
const String& wordMeaning();
const String& wordExample();  // puo' essere vuoto
