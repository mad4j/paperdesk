#pragma once

#include <M5EPD.h>

constexpr int W = 960;
constexpr int H = 540;

extern M5EPD_Canvas canvas;

// Palette in toni di grigio (0 = bianco, 15 = nero)
constexpr uint8_t C_PANEL = 2;       // fondo dei riquadri
constexpr uint8_t C_BORDER = 5;      // bordo dei riquadri
constexpr uint8_t C_GRID = 4;        // griglia dei grafici
constexpr uint8_t C_TEXT = 13;       // testo principale
constexpr uint8_t C_TEXT_SOFT = 9;   // etichette
constexpr uint8_t C_BAR_PREV = 6;    // barre di ieri
constexpr uint8_t C_BAR_TODAY = 11;  // barre di oggi
constexpr uint8_t C_BAR_NOW = 14;    // barra dell'ora corrente

// Dimensioni del testo in pixel
constexpr uint16_t FS_TIME = 90;
constexpr uint16_t FS_VALUE = 60;
constexpr uint16_t FS_UNIT = FS_VALUE / 2;
constexpr uint16_t FS_DECIMAL = FS_VALUE * 2 / 3;  // cifra dopo il punto decimale
constexpr uint16_t FS_PCT = 16;                    // simbolo % della probabilita' di pioggia
constexpr uint16_t FS_TITLE = 28;
constexpr uint16_t FS_DATE = 26;
constexpr uint16_t FS_LABEL = 22;
constexpr uint16_t FS_SMALL = 20;
constexpr uint16_t FS_MINI = 18;  // mesi del calendario annuale
constexpr uint16_t FS_QUOTE_L = 40;  // citazioni, dalla piu' grande alla piu' piccola
constexpr uint16_t FS_QUOTE_M = 32;
constexpr uint16_t FS_QUOTE_S = 26;
constexpr uint16_t FS_CARD_NAME = 50;  // nome della carta Pokemon

// `all` false: solo i corpi della barra in alto (vedi ensureAllFonts).
void initFonts(bool all = true);

// Crea i corpi mancanti, prima di disegnare qualcosa di diverso dalla barra in alto.
void ensureAllFonts();

// Disegna testo sfumato da `fg` a `bg` (livelli di grigio 0-15): `bg` deve
// essere il colore della superficie sottostante.
// Con datum TL restituisce la larghezza del testo disegnato.
int drawText(const char* s, int x, int y, uint8_t datum, uint16_t size,
             uint8_t fg, uint8_t bg);

// Larghezza stimata (in pixel) di `s` disegnata con il corpo `size`.
int estimateTextWidth(const String& s, int size);

// Divide `text` in righe larghe al massimo `maxW` (larghezza stimata), al massimo `maxLines`;
// restituisce il numero di righe. Se il testo non ci sta, le parole in eccesso si perdono.
int wrapText(const String& text, int size, int maxW, String* lines, int maxLines);

void drawPanel(int x, int y, int w, int h);

// Valore grande seguito dall'unita' di misura.
void drawValue(const char* num, const char* unit, int x, int y);

// Invia il canvas allo schermo. Ogni tanto (o con `full`) fa un refresh completo
// per eliminare l'effetto "fantasma" dell'e-ink.
void pushScreen(bool full);

// Come pushScreen(), ma solo per le prime `h` righe dello schermo.
void pushTopStrip(int h, bool full);

// Pagine in verticale: beginPortrait() ricrea il canvas di H x W pixel (540 x 960) da
// disegnare in verticale; endPortrait() lo ruota nel formato orizzontale del pannello,
// lo invia allo schermo e ripristina il canvas orizzontale. Se beginPortrait() fallisce
// il canvas e' gia' ripristinato e non si deve chiamare endPortrait().
bool beginPortrait();
void endPortrait(bool full);
