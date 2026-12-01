// Pagina "Notizie": a tutto schermo e in verticale (il dispositivo si legge ruotato, come il
// calendario annuale). In alto la parola del giorno, sotto i titoli dell'ultimo feed. Non
// c'e' la barra in alto: la pagina non ha nulla che cambi di minuto in minuto e si
// ridisegna solo quando arrivano dati nuovi.

#include "ui.h"
#include "display.h"
#include "net.h"
#include "news.h"
#include "word.h"

// Canvas verticale: largo H (540) e alto W (960).
static const int CW = H;
static const int CH = W;
static const int MARGIN = 15;
static const int GAP = 12;
static const int PAD = 22;

// Toglie l'ultimo carattere UTF-8.
static void dropLastChar(String& s) {
  while (s.length() > 0) {
    uint8_t c = s[s.length() - 1];
    s.remove(s.length() - 1);
    if ((c & 0xC0) != 0x80) break;
  }
}

// Come wrapText(), ma se il testo non ci sta l'ultima riga finisce con i puntini.
// `maxLines` al massimo 7.
static int wrapClamped(const String& text, int size, int maxW, String* lines, int maxLines) {
  String all[8];
  int n = wrapText(text, size, maxW, all, maxLines + 1);
  const bool cut = n > maxLines;
  if (cut) n = maxLines;
  for (int i = 0; i < n; i++) lines[i] = all[i];
  if (cut) {
    String& last = lines[n - 1];
    while (last.length() > 0 && estimateTextWidth(last + "...", size) > maxW) dropLastChar(last);
    last += "...";
  }
  return n;
}

// Riquadro della parola del giorno; restituisce l'altezza usata.
static int drawWordCard(int px, int py, int pw) {
  const int innerW = (pw - 2 * PAD) * 95 / 100;  // la larghezza e' solo stimata
  const int labelH = FS_LABEL * 5 / 4;

  if (!wordAvailable()) {
    const int h = 112;
    drawPanel(px, py, pw, h);
    drawText("Parola del giorno", px + PAD, py + 14, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
    drawText(wifiSsid.length() == 0 ? "Configura il WiFi (tasto centrale 2 s)"
                                    : "Sar\u00E0 scaricata appena possibile",
             px + pw / 2, py + 68, TC_DATUM, FS_SMALL, C_TEXT, C_PANEL);
    return h;
  }

  const String& word = wordText();
  uint16_t wordSize = FS_VALUE;  // la parola si rimpicciolisce se e' lunga
  if (estimateTextWidth(word, wordSize) > innerW) wordSize = FS_QUOTE_L;
  if (estimateTextWidth(word, wordSize) > innerW) wordSize = FS_QUOTE_M;

  const int meanSize = FS_DATE, meanLineH = meanSize * 5 / 4;
  const int exSize = FS_LABEL, exLineH = exSize * 5 / 4, exIndent = 14;
  String mean[6], ex[4];
  const int mn = wrapClamped(wordMeaning(), meanSize, innerW, mean, 6);
  const int en = wordExample().length() > 0
                     ? wrapClamped(wordExample(), exSize, innerW - exIndent, ex, 4)
                     : 0;

  const int wordH = wordSize * 5 / 4;
  const int h = 14 + labelH + 6 + wordH + 12 + 12 + mn * meanLineH +
                (en > 0 ? 12 + en * exLineH : 0) + 18;
  drawPanel(px, py, pw, h);

  int y = py + 14;
  const int x = px + PAD;
  drawText("Parola del giorno", x, y, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  y += labelH + 6;
  drawText(word.c_str(), x, y, TL_DATUM, wordSize, C_TEXT, C_PANEL);
  y += wordH + 12;
  canvas.drawFastHLine(px + 20, y - 6, pw - 40, C_GRID);
  y += 6;
  for (int i = 0; i < mn; i++) {
    drawText(mean[i].c_str(), x, y + i * meanLineH, TL_DATUM, meanSize, C_TEXT, C_PANEL);
  }
  y += mn * meanLineH;
  if (en > 0) {
    y += 12;
    canvas.fillRect(x, y + 2, 3, en * exLineH - 4, C_TEXT_SOFT);
    for (int i = 0; i < en; i++) {
      drawText(ex[i].c_str(), x + exIndent, y + i * exLineH, TL_DATUM, exSize, C_TEXT_SOFT,
               C_PANEL);
    }
  }
  return h;
}

static void drawNewsCard(int px, int py, int pw, int ph) {
  drawPanel(px, py, pw, ph);
  drawText("Ultime notizie", px + PAD, py + 14, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  int upd = newsUpdatedMinute();
  if (upd >= 0) {
    char buf[24];
    snprintf(buf, sizeof(buf), "Agg. %02d:%02d", upd / 60, upd % 60);
    drawText(buf, px + pw - PAD, py + 20, TR_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }
  canvas.drawFastHLine(px + 20, py + 56, pw - 40, C_GRID);

  const int n = newsCount();
  if (n == 0) {
    drawText("Nessuna notizia", px + pw / 2, py + ph / 2 - 20, TC_DATUM, FS_QUOTE_S, C_TEXT,
             C_PANEL);
    drawText(wifiSsid.length() == 0 ? "Configura il WiFi (tasto centrale 2 s)"
                                    : "Verranno scaricate appena possibile",
             px + pw / 2, py + ph / 2 + 22, TC_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
    return;
  }

  const int size = FS_LABEL;
  const int lineH = size * 5 / 4;
  const int gap = 12;
  const int textX = px + 46;
  const int maxW = (pw - 46 - 22) * 95 / 100;
  const int bottom = py + ph - 12;

  int y = py + 70;
  String lines[3];
  for (int i = 0; i < n; i++) {
    const int ln = wrapClamped(newsTitle(i), size, maxW, lines, 3);
    if (y + ln * lineH > bottom) break;
    canvas.fillCircle(px + 30, y + lineH / 2, 4, C_TEXT_SOFT);
    for (int l = 0; l < ln; l++) {
      drawText(lines[l].c_str(), textX, y + l * lineH, TL_DATUM, size, C_TEXT, C_PANEL);
    }
    y += ln * lineH + gap;
  }
}

void drawNewsPanel() {
  const int px = MARGIN, pw = CW - 2 * MARGIN;
  int y = MARGIN;
  y += drawWordCard(px, y, pw) + GAP;
  drawNewsCard(px, y, pw, CH - MARGIN - y);
}
