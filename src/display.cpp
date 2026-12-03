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
static bool fontLoaded = false;
static bool allFonts = false;

// `header`: corpi usati dalla sola barra in alto, che si aggiorna ogni minuto.
static void createRenders(bool all) {
  const struct { uint16_t size, cache; bool header; } renders[] = {
      {FS_TIME, 16, true},    {FS_VALUE, 32, true},    {FS_TITLE, 64, false},
      {FS_DATE, 64, true},    {FS_LABEL, 64, true},    {FS_SMALL, 64, false},
      {FS_MINI, 48, false},
      {FS_UNIT, 16, true},    {FS_QUOTE_L, 48, false}, {FS_QUOTE_M, 48, false},
      {FS_QUOTE_S, 48, false}, {FS_DECIMAL, 16, true}, {FS_PCT, 8, true},
      {FS_CARD_NAME, 48, false}};
  // alcune dimensioni coincidono (es. testo della data e citazione piccola): un corpo
  // gia' creato si salta, perche' createRender() fallirebbe e farebbe ripiegare
  // tutta l'app sul font a bitmap
  for (const auto& r : renders) {
    if ((!all && !r.header) || canvas.isRenderExist(r.size)) continue;
    fontOk = canvas.createRender(r.size, r.cache) == ESP_OK && fontOk;
  }
}

// Con `all` false si creano solo i corpi della barra in alto (risveglio dal deep sleep
// per il solo aggiornamento del minuto); gli altri con ensureAllFonts().
void initFonts(bool all) {
  fontOk = canvas.loadFont(fontStart, fontEnd - fontStart) == ESP_OK;
  fontLoaded = true;
  if (fontOk) createRenders(all);
  allFonts = all;
  // Senza font TTF si ripiega sul font a bitmap (senza antialiasing)
  if (!fontOk) canvas.useFreetypeFont(false);
}

void ensureAllFonts() {
  if (allFonts) return;
  if (!fontLoaded) {  // risveglio senza font (pagina Notizie): ora servono
    initFonts(true);
    return;
  }
  allFonts = true;
  if (!fontOk) return;
  createRenders(true);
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

// Il font TrueType non permette di misurare il testo prima di disegnarlo: la
// larghezza e' stimata con la larghezza media dei caratteri di Lato Bold.
int estimateTextWidth(const String& s, int size) {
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

int wrapText(const String& text, int size, int maxW, String* lines, int maxLines) {
  int n = 0;
  String cur;
  int pos = 0;
  while (pos <= (int)text.length() && n < maxLines) {
    int sp = text.indexOf(' ', pos);
    if (sp < 0) sp = text.length();
    String word = text.substring(pos, sp);
    pos = sp + 1;
    if (word.length() == 0) continue;

    String candidate = cur.length() ? cur + " " + word : word;
    if (cur.length() == 0 || estimateTextWidth(candidate, size) <= maxW) {
      cur = candidate;
    } else {
      lines[n++] = cur;
      cur = word;
    }
  }
  if (cur.length() > 0 && n < maxLines) lines[n++] = cur;
  return n;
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

static RTC_DATA_ATTR int pushCount = 0;

static m5epd_update_mode_t updateMode(bool full) {
  return full || (++pushCount % FULL_REFRESH_EVERY == 0) ? UPDATE_MODE_GC16 : UPDATE_MODE_GL16;
}

void pushScreen(bool full) {
  m5epd_update_mode_t mode = updateMode(full);
#if EPD_STANDBY
  M5.EPD.Active();
#endif
  canvas.pushCanvas(0, 0, mode);
#if EPD_STANDBY
  M5.EPD.StandBy();  // attende la fine dell'aggiornamento, poi riduce i consumi
#endif
}

// Le prime `h` righe del canvas sono contigue in memoria: si trasferisce e si aggiorna
// solo quella fascia a tutta larghezza.
void pushTopStrip(int h, bool full) {
  m5epd_update_mode_t mode = updateMode(full);
#if EPD_STANDBY
  M5.EPD.Active();
#endif
  M5.EPD.WritePartGram4bpp(0, 0, W, h, (uint8_t*)canvas.frameBuffer(0));
  M5.EPD.UpdateArea(0, 0, W, h, mode);
#if EPD_STANDBY
  M5.EPD.StandBy();
#endif
}

bool beginPortrait() {
  canvas.deleteCanvas();
  canvas.createCanvas(H, W);
  if (canvas.frameBuffer() != nullptr) return true;
  canvas.deleteCanvas();
  canvas.createCanvas(W, H);
  return false;
}

// Pixel a 4 bit: il pixel pari e' nel nibble alto del byte (come in M5EPD_Canvas::readPixel).
void endPortrait(bool full) {
  const uint8_t* src = (const uint8_t*)canvas.frameBuffer();
  const size_t size = (size_t)W * H / 2;
  uint8_t* dst = (uint8_t*)ps_malloc(size);
  if (!dst) dst = (uint8_t*)malloc(size);
  if (src && dst) {
    const int srcStride = H / 2;  // il canvas verticale e' largo H pixel
    for (int ly = 0; ly < H; ly++) {
      uint8_t* row = dst + (size_t)ly * (W / 2);
      for (int lx = 0; lx < W; lx += 2) {
        uint8_t pair = 0;
        for (int i = 0; i < 2; i++) {
#if CALENDAR_ROTATE_CW
          const int px = H - 1 - ly, py = lx + i;
#else
          const int px = ly, py = W - 1 - (lx + i);
#endif
          uint8_t v = src[(size_t)py * srcStride + (px >> 1)];
          v = (px & 1) ? (v & 0x0F) : (v >> 4);
          pair |= i == 0 ? v << 4 : v;
        }
        row[lx >> 1] = pair;
      }
    }
    m5epd_update_mode_t mode = updateMode(full);
#if EPD_STANDBY
    M5.EPD.Active();
#endif
    M5.EPD.WritePartGram4bpp(0, 0, W, H, dst);
    M5.EPD.UpdateArea(0, 0, W, H, mode);
#if EPD_STANDBY
    M5.EPD.StandBy();
#endif
  }
  free(dst);
  canvas.deleteCanvas();
  canvas.createCanvas(W, H);
}
