// Pannello "Fortune": la citazione del giorno, centrata e a capo automatico.

#include "ui.h"
#include "display.h"
#include "fortune.h"
#include "net.h"
#include "watermark_data.h"

// Il font TrueType non permette di misurare il testo prima di disegnarlo: la
// larghezza e' stimata con la larghezza media dei caratteri di Lato Bold.
static int estimateWidth(const String& s, int size) {
  float w = 0;
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = s[i];
    if ((c & 0xC0) == 0x80) continue;  // byte di continuazione UTF-8
    if (c == ' ') w += 0.27f;
    else if (strchr("iljI.,;:'!|", c)) w += 0.29f;
    else if (c >= 'A' && c <= 'Z') w += 0.66f;
    else if (c >= '0' && c <= '9') w += 0.58f;
    else w += 0.53f;
  }
  return (int)(w * size);
}

static const int MAX_LINES = 10;

// Divide `text` in righe larghe al massimo `maxW`; restituisce il numero di righe.
static int wrapText(const String& text, int size, int maxW, String* lines) {
  int n = 0;
  String cur;
  int pos = 0;
  while (pos <= (int)text.length() && n < MAX_LINES) {
    int sp = text.indexOf(' ', pos);
    if (sp < 0) sp = text.length();
    String word = text.substring(pos, sp);
    pos = sp + 1;
    if (word.length() == 0) continue;

    String candidate = cur.length() ? cur + " " + word : word;
    if (cur.length() == 0 || estimateWidth(candidate, size) <= maxW) {
      cur = candidate;
    } else {
      lines[n++] = cur;
      cur = word;
    }
  }
  if (cur.length() > 0 && n < MAX_LINES) lines[n++] = cur;
  return n;
}

// Icona del sito come watermark in basso a destra. Si disegna dopo il testo e solo
// sui pixel ancora vuoti (sfondo del pannello): cosi' resta dietro alle scritte, in
// un grigio tenue, senza che le caselle dei caratteri la cancellino.
static void drawWatermark(int x0, int y0) {
  const int darkest = 6;  // tono del tratto pieno
  for (int y = 0; y < WATERMARK_SIZE; y++) {
    for (int x = 0; x < WATERMARK_SIZE; x++) {
      int i = y * WATERMARK_SIZE + x;
      int weight = (i & 1) ? WATERMARK[i >> 1] & 0x0F : WATERMARK[i >> 1] >> 4;
      if (weight == 0 || canvas.readPixel(x0 + x, y0 + y) != C_PANEL) continue;
      canvas.drawPixel(x0 + x, y0 + y, C_PANEL + (weight * (darkest - C_PANEL) + 7) / 15);
    }
  }
}

void drawFortunePanel() {
  const int px = 15, py = 8, pw = 930, ph = 494;
  const int cx = px + pw / 2;
  drawPanel(px, py, pw, ph);

  Quote q;
  if (!fortuneLoad(q)) {
    drawText("Nessuna citazione disponibile", cx, py + ph / 2 - 30, TC_DATUM, FS_QUOTE_S, C_TEXT, C_PANEL);
    drawText(wifiSsid.length() == 0 ? "Configura il WiFi: tasto centrale premuto 2 s"
                                    : "Verr\u00E0 scaricata appena possibile",
             cx, py + ph / 2 + 25, TC_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
    drawWatermark(px + pw - WATERMARK_SIZE - 20, py + ph - WATERMARK_SIZE - 20);
    return;
  }

  // come sul sito: la citazione e' racchiusa tra virgolette
  const String text = "\u201C" + q.text + "\u201D";

  // il corpo piu' grande che sta nell'altezza disponibile
  const int maxW = pw - 110;
  const int availH = ph - 130;
  const uint16_t sizes[] = {FS_QUOTE_L, FS_QUOTE_M, FS_QUOTE_S};
  String lines[MAX_LINES];
  int size = sizes[2], n = 0;
  for (uint16_t s : sizes) {
    size = s;
    n = wrapText(text, s, maxW, lines);
    if (n * s * 5 / 4 <= availH) break;
  }
  const int lineH = size * 5 / 4;

  const int blockH = n * lineH + 30 + FS_TITLE;
  int y = py + (ph - blockH) / 2;
  for (int i = 0; i < n; i++) {
    drawText(lines[i].c_str(), cx, y, TC_DATUM, size, C_TEXT, C_PANEL);
    y += lineH;
  }
  drawText(q.author.c_str(), cx, y + 30, TC_DATUM, FS_TITLE, C_TEXT_SOFT, C_PANEL);
  drawWatermark(px + pw - WATERMARK_SIZE - 20, py + ph - WATERMARK_SIZE - 20);
}
