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

// true se la citazione salvata non e' di oggi e si puo' provare a scaricarla.
bool fortuneDue();

// Scarica il database e salva la citazione di oggi. In caso di errore rimanda il
// prossimo tentativo di un'ora. Collega e scollega il WiFi da sola.
bool fortuneRefresh();
