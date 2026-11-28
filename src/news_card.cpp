// Pagina "Notizie": la barra in alto e, sotto, l'elenco dei titoli dell'ultimo feed.

#include "ui.h"
#include "display.h"
#include "net.h"
#include "news.h"

// Toglie l'ultimo carattere UTF-8.
static void dropLastChar(String& s) {
  while (s.length() > 0) {
    uint8_t c = s[s.length() - 1];
    s.remove(s.length() - 1);
    if ((c & 0xC0) != 0x80) break;
  }
}

void drawNewsCard(int px, int py, int pw, int ph) {
  drawPanel(px, py, pw, ph);
  drawText("Ultime notizie", px + 22, py + 14, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  int upd = newsUpdatedMinute();
  if (upd >= 0) {
    char buf[32];
    snprintf(buf, sizeof(buf), "Aggiornate alle %02d:%02d", upd / 60, upd % 60);
    drawText(buf, px + pw - 22, py + 20, TR_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  }
  canvas.drawFastHLine(px + 20, py + 56, pw - 40, C_GRID);

  const int n = newsCount();
  if (n == 0) {
    drawText("Nessuna notizia", px + pw / 2, py + ph / 2 - 20, TC_DATUM, FS_QUOTE_S, C_TEXT,
             C_PANEL);
    drawText(wifiSsid.length() == 0 ? "Configura il WiFi (tasto centrale 2 s)"
                                    : "Verranno scaricate appena possibile",
             px + pw / 2, py + ph / 2 + 22, TC_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
    return;
  }

  const int size = FS_DATE;
  const int lineH = size * 5 / 4;
  const int gap = 14;
  const int textX = px + 50;
  const int maxW = (pw - 50 - 26) * 95 / 100;  // la larghezza e' solo stimata
  const int bottom = py + ph - 12;

  int y = py + 70;
  String lines[3];
  for (int i = 0; i < n; i++) {
    int ln = wrapText(newsTitle(i), size, maxW, lines, 3);
    if (ln > 2) {  // al massimo due righe: la seconda finisce con i puntini
      ln = 2;
      while (lines[1].length() > 0 && estimateTextWidth(lines[1] + "...", size) > maxW) {
        dropLastChar(lines[1]);
      }
      lines[1] += "...";
    }
    if (y + ln * lineH > bottom) break;
    canvas.fillCircle(px + 30, y + lineH / 2, 4, C_TEXT_SOFT);
    for (int l = 0; l < ln; l++) {
      drawText(lines[l].c_str(), textX, y + l * lineH, TL_DATUM, size, C_TEXT, C_PANEL);
    }
    y += ln * lineH + gap;
  }
}

void drawNewsPanel() {
  drawHeader();
  drawNewsCard(15, 132, 930, 393);
}
