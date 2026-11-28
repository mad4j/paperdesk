// Canvas, font TrueType (Lato Bold, licenza OFL) incorporato nel firmware e
// primitive di disegno comuni. Il testo e' antialiasato: i bordi dei caratteri
// sfumano tra il colore del testo e quello dello sfondo usando i 16 livelli di
// grigio dell'e-ink.

#include "display.h"
#include "config.h"

M5EPD_Canvas canvas(&M5.EPD);

extern const uint8_t fontStart[] asm("_binary_fonts_Lato_Bold_ttf_start");
extern const uint8_t fontEnd[] asm("_binary_fonts_Lato_Bold_ttf_end");

static bool fontOk = false;

void initFonts() {
  fontOk = canvas.loadFont(fontStart, fontEnd - fontStart) == ESP_OK;
  if (fontOk) {
    const struct { uint16_t size, cache; } renders[] = {
        {FS_TIME, 16},      {FS_VALUE, 32},     {FS_TITLE, 64},   {FS_DATE, 64},
        {FS_LABEL, 64},     {FS_SMALL, 64},     {FS_UNIT, 16},    {FS_QUOTE_L, 48},
        {FS_QUOTE_M, 48},   {FS_QUOTE_S, 48},   {FS_DECIMAL, 16}};
    // alcune dimensioni coincidono (es. testo della data e citazione piccola): un corpo
    // gia' creato si salta, perche' createRender() fallirebbe e farebbe ripiegare
    // tutta l'app sul font a bitmap
    for (const auto& r : renders) {
      if (canvas.isRenderExist(r.size)) continue;
      fontOk = canvas.createRender(r.size, r.cache) == ESP_OK && fontOk;
    }
  }
  // Senza font TTF si ripiega sul font a bitmap (senza antialiasing)
  if (!fontOk) canvas.useFreetypeFont(false);
}

int drawText(const char* s, int x, int y, uint8_t datum, uint16_t size,
             uint8_t fg, uint8_t bg) {
  if (fontOk) {
    canvas.setTextSize(size);
    canvas.setTextColor(fg, bg);
  } else {
    canvas.setTextSize(constrain(size / 11, 1, 7));
    canvas.setTextColor(fg);
  }
  canvas.setTextDatum(datum);
  return canvas.drawString(s, x, y);
}

void drawPanel(int x, int y, int w, int h) {
  canvas.fillRoundRect(x, y, w, h, 14, C_PANEL);
  canvas.drawRoundRect(x, y, w, h, 14, C_BORDER);
}

// Il margine di 4 px evita che lo sfondo dell'unita' cancelli l'ultima cifra.
// L'unita' e' allineata in alto al numero e vicina ad esso.
void drawValue(const char* num, const char* unit, int x, int y) {
  int w = drawText(num, x, y, TL_DATUM, FS_VALUE, C_TEXT, C_PANEL);
  // le cifre iniziano piu' in basso del bordo del testo in proporzione al corpo
  const int topShift = (FS_VALUE - FS_UNIT) * 27 / 100;
  drawText(unit, x + w + 4, y + topShift, TL_DATUM, FS_UNIT, C_TEXT, C_PANEL);
}

void pushScreen(bool full) {
  static RTC_DATA_ATTR int count = 0;
  bool gc = full || (++count % 15 == 0);
#if EPD_STANDBY
  M5.EPD.Active();
#endif
  canvas.pushCanvas(0, 0, gc ? UPDATE_MODE_GC16 : UPDATE_MODE_GL16);
#if EPD_STANDBY
  M5.EPD.StandBy();  // attende la fine dell'aggiornamento, poi riduce i consumi
#endif
}
