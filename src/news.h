#pragma once

#include <Arduino.h>

// Titoli dell'ultimo feed di notizie scaricato (salvati in NVS, quindi disponibili anche
// senza rete e dopo un riavvio).
constexpr int NEWS_MAX_ITEMS = 8;

extern int32_t minutesToNews;  // minuti prima del prossimo aggiornamento

bool newsDue();

// Scarica il feed NEWS_URL e salva i primi titoli. In caso di errore riprova tra poco.
// Collega e scollega il WiFi da sola.
bool newsRefresh();

int newsCount();
const String& newsTitle(int i);

// Ora (minuti dalla mezzanotte) dell'ultimo aggiornamento riuscito; -1 se mai riuscito.
int newsUpdatedMinute();

// Testo con le entita' XML/HTML sostituite (nominali e numeriche) e gli spazi raccolti.
String decodeText(const String& in);
