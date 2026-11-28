#pragma once

#include <Arduino.h>

// Citazione del giorno. Il contenuto e' lo stesso della pagina
// https://mad4j.github.io/fortune-js/: si scarica quotes.json e si sceglie la
// citazione con lo stesso algoritmo del sito (seed = giorno UTC).
struct Quote {
  String text;
  String author;
};

extern int32_t fortuneDay;         // giorno UTC della citazione salvata (0 = nessuna)
extern int32_t minutesToFortune;   // minuti prima del prossimo tentativo di download

// Legge dalla NVS il giorno della citazione salvata (richiede storageBegin()).
void fortuneInit();

// Carica la citazione salvata; false se non ce n'e'.
bool fortuneLoad(Quote& q);

// true se la citazione di oggi non e' ancora stata scelta e si puo' farlo (con la copia
// locale del database, o scaricandola).
bool fortuneDue();

// true se per scegliere la citazione serve la rete: manca la copia locale del database o
// va rivalidata. Si puo' chiamare solo con il WiFi configurato.
bool fortuneNeedsNetwork();

// Sceglie e salva la citazione di oggi dalla copia locale del database, aggiornandola
// prima dal sito se serve. In caso di errore rimanda il prossimo tentativo di un'ora.
// Se serve la rete collega e scollega il WiFi da sola (o usa la WifiSession in corso).
bool fortuneRefresh();
