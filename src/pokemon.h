#pragma once

#include <Arduino.h>

// Carta Pokemon casuale (da TCGdex, https://tcgdex.dev): a ogni visita della pagina se ne
// scarica una nuova, ridotta a 16 grigi e salvata in flash (LittleFS); nome, serie, rarita',
// quotazione in euro e, se supera 1 €, icona dell'andamento rispetto alla media a 30 giorni
// stanno in NVS, quindi l'ultima carta si vede anche senza rete e dopo un riavvio.

extern int32_t minutesToPokemon;  // minuti prima del prossimo tentativo di download

// Da chiamare quando si apre la pagina: prenota una nuova carta (il download parte dopo
// pochi secondi, se la pagina e' ancora aperta).
void pokemonVisit();

// true se va scaricata una nuova carta: la pagina e' aperta, ne e' stata prenotata una e la
// rete e' disponibile.
bool pokemonDue();

// Sceglie una carta a caso, la scarica e la salva. Restituisce true se la pagina va
// ridisegnata: la carta e' cambiata, o il download e' fallito mentre si vedeva l'icona
// Pokeball (che aspetta la carta nuova). Collega e scollega il WiFi da sola (o usa la
// WifiSession in corso).
bool pokemonRefresh();

// Pagina Pokemon sul canvas verticale (`portrait`, vedi beginPortrait() in display.h) o,
// senza memoria per quello, solo un messaggio sul canvas orizzontale. Mentre si attende la
// carta nuova mostra al suo posto una Pokeball.
void drawPokemonPanel(bool portrait);
