// PaperDesk - mini stazione da scrivania per M5Paper
// Mostra ora, data, temperatura e umidita' correnti e il loro andamento.

#include <M5EPD.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <time.h>
#include <driver/rtc_io.h>
#include "config.h"

static const int W = 960;
static const int H = 540;
bool syncing = false;
static const int SAVE_EVERY = 6;  // salva lo storico in NVS ogni N campioni

M5EPD_Canvas canvas(&M5.EPD);
Preferences prefs;

float curTemp = 0;
float curHum = 0;
int lastMinute RTC_DATA_ATTR = -1;

// Un campione ogni SAMPLE_INTERVAL_MIN minuti (deve dividere 60).
static_assert(60 % SAMPLE_INTERVAL_MIN == 0, "SAMPLE_INTERVAL_MIN deve dividere 60");
static const int SLOTS = 1440 / SAMPLE_INTERVAL_MIN;
static const int16_t NO_DATA = INT16_MIN;

// Valori in decimi di grado / di %, indicizzati per fascia oraria del giorno.
struct History {
  int32_t day;  // giorno a cui si riferiscono i dati "oggi"
  int16_t temp[SLOTS], tempPrev[SLOTS];
  int16_t hum[SLOTS], humPrev[SLOTS];
};
// Lo stato che deve sopravvivere al deep sleep sta in memoria RTC (RTC_DATA_ATTR);
// senza deep sleep e' semplice RAM.
RTC_DATA_ATTR History hist = {};
RTC_DATA_ATTR int lastSlot = -1;
RTC_DATA_ATTR int samplesSinceSave = 0;

static const char* DAYS[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
static const char* MONTHS[] = {"Gen", "Feb", "Mar", "Apr", "Mag", "Giu",
                               "Lug", "Ago", "Set", "Ott", "Nov", "Dic"};

// =====================================================================
//  Utilita'
// =====================================================================

void render(bool full = false);

int batteryPct() {
  int mv = (int)M5.getBatteryVoltage();
  int p = (mv - 3300) * 100 / (4350 - 3300);
  return constrain(p, 0, 100);
}

// L'M5Paper non espone lo stato di carica: lo si deduce dalla tensione. In carica
// se e' molto alta (alimentazione USB) oppure se sale rispetto a pochi minuti fa;
// si esce dallo stato se la tensione scende.
RTC_DATA_ATTR bool charging = false;
RTC_DATA_ATTR bool lowBattery = false;  // batteria scarica e non in carica: modalita' risparmio

void updateCharging() {
  static const int N = 5;
  static RTC_DATA_ATTR int hist[N];
  static RTC_DATA_ATTR int count = 0;

  int mv = (int)M5.getBatteryVoltage();
  if (count == N) {
    int delta = mv - hist[0];
    if (delta >= BATTERY_RISE_MV) charging = true;
    else if (delta <= -BATTERY_RISE_MV / 2) charging = false;
    memmove(hist, hist + 1, (N - 1) * sizeof(int));
    hist[N - 1] = mv;
  } else {
    hist[count++] = mv;
  }
  if (mv >= BATTERY_CHARGING_MV) charging = true;
  lowBattery = !charging && batteryPct() < LOW_BATTERY_PCT;
}

// =====================================================================
//  Font TrueType (Lato Bold, licenza OFL) incorporato nel firmware.
//  Il testo e' antialiasato: i bordi dei caratteri sfumano tra il colore del
//  testo e quello dello sfondo usando i 16 livelli di grigio dell'e-ink.
// =====================================================================

extern const uint8_t fontStart[] asm("_binary_fonts_Lato_Bold_ttf_start");
extern const uint8_t fontEnd[] asm("_binary_fonts_Lato_Bold_ttf_end");

// Dimensioni in pixel
static const uint16_t FS_TIME = 80;
static const uint16_t FS_VALUE = 60;
static const uint16_t FS_UNIT = FS_VALUE / 2;
static const uint16_t FS_TITLE = 28;
static const uint16_t FS_DATE = 26;
static const uint16_t FS_LABEL = 22;
static const uint16_t FS_SMALL = 20;

bool fontOk = false;

void initFonts() {
  fontOk = canvas.loadFont(fontStart, fontEnd - fontStart) == ESP_OK;
  if (fontOk) {
    const struct { uint16_t size, cache; } renders[] = {
        {FS_TIME, 16},  {FS_VALUE, 32}, {FS_TITLE, 64}, {FS_DATE, 64},
        {FS_LABEL, 64}, {FS_SMALL, 64}, {FS_UNIT, 16}};
    for (const auto& r : renders) {
      fontOk = canvas.createRender(r.size, r.cache) == ESP_OK && fontOk;
    }
  }
  // Senza font TTF si ripiega sul font a bitmap (senza antialiasing)
  if (!fontOk) canvas.useFreetypeFont(false);
}

// Disegna testo sfumato da `fg` a `bg` (livelli di grigio 0-15): `bg` deve
// essere il colore della superficie sottostante.
// Con datum TL restituisce la larghezza del testo disegnato.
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


// =====================================================================
//  Orologio (RTC) e sincronizzazione
// =====================================================================

void setRtcFromTm(const struct tm& ti) {
  rtc_time_t rt;
  rt.hour = ti.tm_hour;
  rt.min = ti.tm_min;
  rt.sec = ti.tm_sec;
  M5.RTC.setTime(&rt);

  rtc_date_t rd;
  rd.year = ti.tm_year + 1900;
  rd.mon = ti.tm_mon + 1;
  rd.day = ti.tm_mday;
  rd.week = ti.tm_wday;
  M5.RTC.setDate(&rd);
}

void setRtcFromCompileTime() {
  static const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0};
  int day = 1, year = 2026, hh = 0, mm = 0, ss = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
  sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  const char* p = strstr(months, mon);
  int m = p ? (int)(p - months) / 3 : 0;

  struct tm ti = {};
  ti.tm_year = year - 1900;
  ti.tm_mon = m;
  ti.tm_mday = day;
  ti.tm_hour = hh;
  ti.tm_min = mm;
  ti.tm_sec = ss;
  mktime(&ti);  // normalizza e calcola tm_wday
  setRtcFromTm(ti);
}

// Credenziali WiFi: salvate in NVS dalla configurazione sul dispositivo.
String wifiSsid;
String wifiPass;
bool wifiLinked = false;  // collegato alla rete (solo durante la sincronizzazione)
RTC_DATA_ATTR bool lastSyncOk = true;  // esito dell'ultima sincronizzazione

void loadWifi() {
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
}

bool syncTimeNtp() {
  if (wifiSsid.length() == 0) return false;

  bool ok = false;
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(200);

  if (WiFi.status() == WL_CONNECTED) {
    wifiLinked = true;
    render();  // mostra l'icona Wi-Fi attiva
    configTzTime(TZ_INFO, "pool.ntp.org", "time.google.com");
    struct tm ti;
    if (getLocalTime(&ti, 10000)) {
      setRtcFromTm(ti);
      ok = true;
    }
  }
  wifiLinked = false;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return ok;
}

bool ensureTime() {
  bool synced = syncTimeNtp();
  rtc_date_t d;
  M5.RTC.getDate(&d);
  if (!synced && d.year < 2025) setRtcFromCompileTime();
  return synced;
}

// Sincronizzazione periodica: ogni CLOCK_SYNC_HOURS ore, oppure dopo un'ora
// se l'ultimo tentativo e' fallito.
// Minuti mancanti alla prossima sincronizzazione (contati con l'RTC, cosi' vale
// anche attraverso il deep sleep, dove millis() ripartirebbe da zero).
RTC_DATA_ATTR int32_t minutesToSync = 0;

void scheduleSync(bool ok) {
  lastSyncOk = ok;
  minutesToSync = ok ? CLOCK_SYNC_HOURS * 60 : 60;
}

bool syncDue() {
  return wifiSsid.length() > 0 && !lowBattery && minutesToSync <= 0;
}

// =====================================================================
//  Sensore e storico
// =====================================================================

void readSensor() {
  M5.SHT30.UpdateData();
  curTemp = M5.SHT30.GetTemperature() + TEMP_OFFSET;
  curHum = M5.SHT30.GetRelHumidity();
}

void clearSeries(int16_t* a) {
  for (int i = 0; i < SLOTS; i++) a[i] = NO_DATA;
}

void saveHistory() {
  prefs.putBytes("hist2", &hist, sizeof(hist));
}

void loadHistory() {
  prefs.begin("paperdesk", false);
  prefs.remove("hist");
  bool ok = prefs.getBytesLength("hist2") == sizeof(hist) &&
            prefs.getBytes("hist2", &hist, sizeof(hist)) == sizeof(hist);
  if (!ok) {
    hist.day = 0;
    clearSeries(hist.temp);
    clearSeries(hist.tempPrev);
    clearSeries(hist.hum);
    clearSeries(hist.humPrev);
  }
}

// Numero progressivo del giorno corrente (calcolato a mezzogiorno per
// evitare errori dovuti al cambio dell'ora legale).
int32_t dayNumber() {
  rtc_date_t d;
  M5.RTC.getDate(&d);
  struct tm ti = {};
  ti.tm_year = d.year - 1900;
  ti.tm_mon = d.mon - 1;
  ti.tm_mday = d.day;
  ti.tm_hour = 12;
  return (int32_t)(mktime(&ti) / 86400);
}

int currentSlot() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  return ((int)t.hour * 60 + (int)t.min) / SAMPLE_INTERVAL_MIN;
}

// Al cambio giorno "oggi" diventa "ieri"; se mancano dati di ieri resta vuoto.
void checkDayRollover() {
  int32_t today = dayNumber();
  if (today == hist.day) return;
  if (today == hist.day + 1) {
    memcpy(hist.tempPrev, hist.temp, sizeof(hist.temp));
    memcpy(hist.humPrev, hist.hum, sizeof(hist.hum));
  } else {
    clearSeries(hist.tempPrev);
    clearSeries(hist.humPrev);
  }
  clearSeries(hist.temp);
  clearSeries(hist.hum);
  hist.day = today;
  saveHistory();
}

void recordSample() {
  int slot = currentSlot();
  lastSlot = slot;
  hist.temp[slot] = (int16_t)lroundf(curTemp * 10);
  hist.hum[slot] = (int16_t)lroundf(curHum * 10);
  if (++samplesSinceSave >= SAVE_EVERY) {
    samplesSinceSave = 0;
    saveHistory();
  }
}

// =====================================================================
//  Disegno
// =====================================================================

// Palette in toni di grigio (0 = bianco, 15 = nero)
const uint8_t C_PANEL = 2;       // fondo dei riquadri
const uint8_t C_BORDER = 5;      // bordo dei riquadri
const uint8_t C_GRID = 4;        // griglia dei grafici
const uint8_t C_TEXT = 13;       // testo principale
const uint8_t C_TEXT_SOFT = 9;   // etichette
const uint8_t C_BAR_PREV = 6;    // barre di ieri
const uint8_t C_BAR_TODAY = 11;  // barre di oggi
const uint8_t C_BAR_NOW = 14;    // barra dell'ora corrente

void drawPanel(int x, int y, int w, int h) {
  canvas.fillRoundRect(x, y, w, h, 14, C_PANEL);
  canvas.drawRoundRect(x, y, w, h, 14, C_BORDER);
}

// Valore grande seguito dall'unita' di misura a meta' altezza, allineata in
// alto al numero e vicina ad esso. Il margine di 4 px evita che lo sfondo
// dell'unita' cancelli l'ultima cifra.
void drawValue(const char* num, const char* unit, int x, int y) {
  int w = drawText(num, x, y, TL_DATUM, FS_VALUE, C_TEXT, C_PANEL);
  // le cifre iniziano piu' in basso del bordo del testo in proporzione al corpo
  const int topShift = (FS_VALUE - FS_UNIT) * 27 / 100;
  drawText(unit, x + w + 4, y + topShift, TL_DATUM, FS_UNIT, C_TEXT, C_PANEL);
}

// Fulmine (icona "in carica") con origine in alto a sinistra, 16x30 px.
void drawBolt(int x, int y, uint8_t color) {
  canvas.fillTriangle(x + 11, y, x + 1, y + 17, x + 9, y + 17, color);
  canvas.fillTriangle(x + 7, y + 13, x + 15, y + 13, x + 5, y + 30, color);
}

// Glifo di sincronizzazione (due frecce circolari) centrato in (cx, cy).
void drawSyncGlyph(int cx, int cy, uint8_t color) {
  const float r = 13;
  for (int k = 0; k < 2; k++) {
    float a0 = (k * 180 + 20) * DEG_TO_RAD;
    float a1 = (k * 180 + 150) * DEG_TO_RAD;
    for (float a = a0; a <= a1; a += 0.07f) {
      canvas.fillCircle(cx + lroundf(r * cosf(a)), cy + lroundf(r * sinf(a)), 2, color);
    }
    // punta della freccia all'estremita' finale dell'arco
    float px = cx + r * cosf(a1), py = cy + r * sinf(a1);
    float tx = -sinf(a1), ty = cosf(a1);
    float nx = cosf(a1), ny = sinf(a1);
    canvas.fillTriangle(lroundf(px + tx * 9), lroundf(py + ty * 9),
                        lroundf(px + nx * 7), lroundf(py + ny * 7),
                        lroundf(px - nx * 7), lroundf(py - ny * 7), color);
  }
}

// Glifo Wi-Fi (punto e tre archi) con il punto in (cx, cy); barrato se `off`.
void drawWifiGlyph(int cx, int cy, uint8_t color, bool off) {
  canvas.fillCircle(cx, cy, 3, color);
  for (int r = 10; r <= 26; r += 8) {
    for (float a = 225 * DEG_TO_RAD; a <= 315 * DEG_TO_RAD; a += 0.05f) {
      canvas.fillCircle(cx + lroundf(r * cosf(a)), cy + lroundf(r * sinf(a)), 2, color);
    }
  }
  if (off) {  // barra con un bordo chiaro per staccarla dagli archi
    canvas.drawLine(cx - 18, cy - 30, cx + 18, cy + 6, 6, C_PANEL);
    canvas.drawLine(cx - 18, cy - 30, cx + 18, cy + 6, 3, C_TEXT_SOFT);
  }
}

// Pannello di stato a destra: Wi-Fi (scuro mentre e' collegato, chiaro
// e barrato se non configurato o se l'ultima sincronizzazione e' fallita) e,
// sotto, l'icona di sincronizzazione dell'orologio, visibile solo mentre sincronizza.
void drawStatusPanel(int px, int pw) {
  const int cx = px + pw / 2;
  bool off = wifiSsid.length() == 0 || !lastSyncOk;
  uint8_t color = wifiLinked ? C_TEXT : (off ? C_BAR_PREV : C_TEXT_SOFT);
  drawWifiGlyph(cx, 50, color, off && !wifiLinked);

  if (syncing) drawSyncGlyph(cx, 92, C_TEXT);
}

// Batteria: icona con il livello di carica (e il fulmine al centro quando e' in
// carica) e, sotto, la percentuale in tono discreto. Centrata nella sezione di
// sinistra del pannello, larga 175 px a partire da `px`.
void drawBattery(int px) {
  const int bw = 70, bh = 38;
  const int bx = px + 87 - (bw + 6) / 2, by = 24;
  int pct = batteryPct();

  canvas.drawRoundRect(bx, by, bw, bh, 7, C_TEXT);
  canvas.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 6, C_TEXT);
  canvas.fillRoundRect(bx + bw, by + 11, 6, 16, 2, C_TEXT);
  int fw = max(pct > 0 ? 3 : 0, (bw - 10) * pct / 100);
  if (fw > 0) {
    // in carica il riempimento e' chiaro, per far risaltare il fulmine
    canvas.fillRoundRect(bx + 5, by + 5, fw, bh - 10, 3, charging ? C_BAR_PREV : C_BAR_TODAY);
  }
  if (charging) drawBolt(bx + (bw - 16) / 2, by + 4, C_TEXT);

  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", pct);
  drawText(buf, bx + (bw + 6) / 2, by + bh + 10, TC_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);
}

void drawHeader() {
  rtc_time_t t;
  rtc_date_t d;
  M5.RTC.getTime(&t);
  M5.RTC.getDate(&d);

  char buf[48];

  drawPanel(15, 8, 260, 112);
  drawPanel(285, 8, 215, 112);
  drawPanel(510, 8, 170, 112);
  drawPanel(690, 8, 255, 112);
  canvas.drawFastVLine(865, 24, 80, C_GRID);  // separa la batteria dalle icone di stato

  drawStatusPanel(870, 75);

  // ora e data
  snprintf(buf, sizeof(buf), "%02d:%02d", (int)t.hour, (int)t.min);
  drawText(buf, 35, 12, TL_DATUM, FS_TIME, C_TEXT, C_PANEL);

  snprintf(buf, sizeof(buf), "%s %d %s %d", DAYS[d.week % 7], (int)d.day,
           MONTHS[(d.mon + 11) % 12], (int)d.year);
  drawText(buf, 35, 84, TL_DATUM, FS_DATE, C_TEXT_SOFT, C_PANEL);

  // temperatura e umidita' correnti
  snprintf(buf, sizeof(buf), "%.1f", curTemp);
  drawValue(buf, "\u00B0C", 305, 16);
  snprintf(buf, sizeof(buf), "%.0f", curHum);
  drawValue(buf, "%", 530, 16);

  drawText("Temperatura", 305, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);
  drawText("Umidit\u00E0", 530, 82, TL_DATUM, FS_LABEL, C_TEXT_SOFT, C_PANEL);

  drawBattery(690);
}
// Media oraria di una serie (24 valori); NO_DATA se nell'ora non ci sono campioni.
void hourlyAverage(const int16_t* data, float* out) {
  const int perHour = 60 / SAMPLE_INTERVAL_MIN;
  for (int h = 0; h < 24; h++) {
    float sum = 0;
    int n = 0;
    for (int i = 0; i < perHour; i++) {
      int16_t v = data[h * perHour + i];
      if (v != NO_DATA) {
        sum += v / 10.0f;
        n++;
      }
    }
    out[h] = n ? sum / n : NAN;
  }
}

void drawBar(int x, int baseY, int w, int h, uint8_t color) {
  if (h < 1) h = 1;
  if (h >= 6) {
    canvas.fillRoundRect(x, baseY - h, w, h, 2, color);
  } else {
    canvas.fillRect(x, baseY - h, w, h, color);
  }
}

// Grafico a barre giornaliero (asse X = ore del giorno): per ogni ora una barra
// per ieri e una per oggi, affiancate. L'asse Y si adatta ai dati: arrotondato
// a multipli di `snap`, con ampiezza minima `minSpan`, limitato a [limLo, limHi].
void drawChart(const char* title, int px, int py, int pw, int ph,
               const int16_t* today, const int16_t* prev, float snap,
               float minSpan, float limLo, float limHi, int decimals) {
  char buf[32];
  drawText(title, px - 60, py - 46, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  // legenda
  int lx = px + pw - 150, ly = py - 30;
  canvas.fillRoundRect(lx, ly - 7, 14, 14, 3, C_BAR_PREV);
  drawText("ieri", lx + 20, ly, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  lx += 80;
  canvas.fillRoundRect(lx, ly - 7, 14, 14, 3, C_BAR_TODAY);
  drawText("oggi", lx + 20, ly, ML_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);

  float avgToday[24], avgPrev[24];
  hourlyAverage(today, avgToday);
  hourlyAverage(prev, avgPrev);

  // intervallo dell'asse Y su entrambe le serie
  float lo = 1e9f, hi = -1e9f;
  for (int h = 0; h < 24; h++) {
    for (float v : {avgToday[h], avgPrev[h]}) {
      if (isnan(v)) continue;
      lo = min(lo, v);
      hi = max(hi, v);
    }
  }
  if (hi < lo) {
    lo = 0;
    hi = minSpan;
  }
  float mid = (lo + hi) / 2;
  if (hi - lo < minSpan) {
    lo = mid - minSpan / 2;
    hi = mid + minSpan / 2;
  }
  lo = floorf(lo / snap) * snap - snap;  // un gradino sotto il minimo: la barra piu' bassa resta visibile
  hi = ceilf(hi / snap) * snap;
  if (lo < limLo) lo = limLo;
  if (hi > limHi) hi = limHi;
  if (hi <= lo) hi = lo + snap;

  // griglia orizzontale e valori sull'asse Y
  for (int k = 0; k < 3; k++) {
    int y = py + ph - k * ph / 2;
    if (k > 0) canvas.drawFastHLine(px, y, pw, C_GRID);
    snprintf(buf, sizeof(buf), "%.*f", decimals, lo + k * (hi - lo) / 2);
    drawText(buf, px - 8, y, MR_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }

  // barre: ieri (grigio chiaro) a sinistra, oggi (grigio scuro) a destra;
  // l'ora corrente e' evidenziata con il tono piu' scuro
  const int baseY = py + ph;
  const int nowHour = currentSlot() * SAMPLE_INTERVAL_MIN / 60;
  for (int h = 0; h < 24; h++) {
    int x0 = px + h * pw / 24;
    int slotW = px + (h + 1) * pw / 24 - x0;
    int bw = (slotW - 3) / 2;
    float v[2] = {avgPrev[h], avgToday[h]};
    for (int s = 0; s < 2; s++) {
      if (isnan(v[s])) continue;
      float c = constrain(v[s], lo, hi);
      int bh = (int)((c - lo) / (hi - lo) * (ph - 4));
      uint8_t color = s == 0 ? C_BAR_PREV : (h == nowHour ? C_BAR_NOW : C_BAR_TODAY);
      drawBar(x0 + 1 + s * (bw + 1), baseY, bw, bh, color);
    }
  }

  // linea di base e ore del giorno
  canvas.drawFastHLine(px, baseY, pw, C_BORDER);
  for (int h = 0; h <= 24; h += 6) {
    int x = px + h * pw / 24;
    canvas.drawFastVLine(x, baseY, 5, C_BORDER);
    snprintf(buf, sizeof(buf), "%02d", h);
    drawText(buf, x, baseY + 8, TC_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }
}

void render(bool full) {
  static RTC_DATA_ATTR int count = 0;
  canvas.fillCanvas(0);
  drawHeader();
  drawPanel(15, 132, 460, 370);
  drawPanel(485, 132, 460, 370);
  drawChart("Temperatura", 90, 190, 375, 270, hist.temp, hist.tempPrev, 1.0f,
            4.0f, -50.0f, 100.0f, 1);
  drawChart("Umidit\u00E0", 560, 190, 375, 270, hist.hum, hist.humPrev, 5.0f, 10.0f,
            0.0f, 100.0f, 0);

  // Ogni tanto un refresh completo per eliminare l'effetto "fantasma" dell'e-ink
  bool gc = full || (++count % 15 == 0);
#if EPD_STANDBY
  M5.EPD.Active();
#endif
  canvas.pushCanvas(0, 0, gc ? UPDATE_MODE_GC16 : UPDATE_MODE_GL16);
#if EPD_STANDBY
  M5.EPD.StandBy();  // attende la fine dell'aggiornamento, poi riduce i consumi
#endif
}

// =====================================================================
//  Sincronizzazione automatica dell'orologio
// =====================================================================

void syncClock(bool fullFirst = false) {
  syncing = true;
  render(fullFirst);
  bool ok = syncTimeNtp();
  syncing = false;
  scheduleSync(ok);
  checkDayRollover();
  render(true);
}

// =====================================================================
//  Configurazione WiFi dal dispositivo: il M5Paper crea una rete propria
//  (con password casuale mostrata sullo schermo, anche come QR) e una pagina
//  web in cui scegliere la rete di casa. Le credenziali vanno in NVS.
//  Si apre tenendo premuto il tasto centrale per 2 secondi (o al primo
//  avvio senza credenziali); il tasto centrale annulla.
// =====================================================================

static const char* AP_SSID = "PaperDesk";
static const uint32_t SETUP_TIMEOUT_MS = 5UL * 60 * 1000;

WebServer webServer(80);
DNSServer dnsServer;
String netOptions;
bool setupDone = false;

String htmlEscape(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else if (c == '\'') o += "&#39;";
    else o += c;
  }
  return o;
}

String pageHead() {
  return F("<!doctype html><html><head><meta charset=utf-8>"
           "<meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>PaperDesk</title><style>"
           "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px}"
           "input,button{width:100%;box-sizing:border-box;font-size:18px;padding:10px;margin:6px 0 14px}"
           "button{background:#222;color:#fff;border:0;border-radius:6px}"
           "button.s{background:#999}</style></head><body><h2>PaperDesk - WiFi</h2>");
}

void handleRoot() {
  String p = pageHead();
  p += F("<form method=post action=/save><label>Rete WiFi</label>"
         "<input name=s list=n required autocapitalize=none autocorrect=off value=\"");
  p += htmlEscape(wifiSsid);
  p += F("\"><datalist id=n>");
  p += netOptions;
  p += F("</datalist><label>Password</label><input name=p type=password>"
         "<button>Salva e collega</button></form>");
  if (wifiSsid.length() > 0) {
    p += F("<form method=post action=/forget><button class=s>Dimentica la rete salvata</button></form>");
  }
  p += F("</body></html>");
  webServer.send(200, "text/html", p);
}

void handleSave() {
  String s = webServer.arg("s");
  s.trim();
  if (s.length() == 0) {
    webServer.send(400, "text/plain", "Nome della rete mancante");
    return;
  }
  wifiSsid = s;
  wifiPass = webServer.arg("p");
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  webServer.send(200, "text/html",
                 pageHead() + F("<p>Salvato. Il dispositivo si sta collegando a <b>") +
                     htmlEscape(wifiSsid) + F("</b>.</p></body></html>"));
  setupDone = true;
}

void handleForget() {
  wifiSsid = "";
  wifiPass = "";
  prefs.putString("ssid", "");
  prefs.putString("pass", "");
  webServer.send(200, "text/html",
                 pageHead() + F("<p>Rete dimenticata.</p></body></html>"));
  setupDone = true;
}

void drawSetupScreen(const char* apPass) {
  canvas.fillCanvas(0);
  drawText("Configurazione WiFi", 40, 30, TL_DATUM, FS_VALUE, C_TEXT, 0);

  char buf[96];
  drawText("1. Collegati alla rete WiFi:", 40, 140, TL_DATUM, FS_DATE, C_TEXT, 0);
  snprintf(buf, sizeof(buf), "%s   (password %s)", AP_SSID, apPass);
  drawText(buf, 80, 178, TL_DATUM, FS_TITLE, C_TEXT, 0);
  drawText("2. Si apre la pagina di configurazione", 40, 240, TL_DATUM, FS_DATE, C_TEXT, 0);
  drawText("(altrimenti apri nel browser 192.168.4.1)", 80, 276, TL_DATUM, FS_LABEL, C_TEXT_SOFT, 0);
  drawText("3. Scegli la tua rete e inserisci la password", 40, 330, TL_DATUM, FS_DATE, C_TEXT, 0);
  drawText("Tasto centrale: annulla", 40, 460, TL_DATUM, FS_LABEL, C_TEXT_SOFT, 0);

  // QR code per collegarsi alla rete con la fotocamera del telefono
  snprintf(buf, sizeof(buf), "WIFI:T:WPA;S:%s;P:%s;;", AP_SSID, apPass);
  canvas.qrcode(buf, 700, 150, 200, 4);
  canvas.pushCanvas(0, 0, UPDATE_MODE_GC16);
}

// Restituisce true se l'utente ha salvato (o rimosso) la rete.
bool runWifiSetup(uint32_t timeoutMs = SETUP_TIMEOUT_MS) {
  // l'elenco delle reti va letto prima di attivare il punto di accesso
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  netOptions = "";
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    netOptions += "<option value=\"" + htmlEscape(WiFi.SSID(i)) + "\">";
  }
  WiFi.scanDelete();

  char apPass[9];
  snprintf(apPass, sizeof(apPass), "%08lu", (unsigned long)(esp_random() % 100000000UL));
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, apPass);
  dnsServer.start(53, "*", WiFi.softAPIP());  // portale captive: ogni indirizzo porta alla pagina

  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/save", HTTP_POST, handleSave);
  webServer.on("/forget", HTTP_POST, handleForget);
  webServer.onNotFound([]() {
    webServer.sendHeader("Location", "http://192.168.4.1/");
    webServer.send(302, "text/plain", "");
  });
  webServer.begin();

  drawSetupScreen(apPass);

  setupDone = false;
  uint32_t t0 = millis();
  M5.update();
  while (!setupDone && millis() - t0 < timeoutMs) {
    dnsServer.processNextRequest();
    webServer.handleClient();
    M5.update();
    if (M5.BtnP.wasPressed()) break;
    delay(5);
  }
  if (setupDone) {  // lascia il tempo di consegnare la risposta al browser
    uint32_t t1 = millis();
    while (millis() - t1 < 800) {
      webServer.handleClient();
      delay(5);
    }
  }

  webServer.stop();
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  return setupDone;
}

void openWifiSetup() {
  bool changed = runWifiSetup();
  if (changed && wifiSsid.length() > 0) {
    syncClock(true);
  } else {
    render(true);
  }
}

// =====================================================================
//  Setup / loop
// =====================================================================

// Elaborazione di un cambio di minuto: storico, sensore, stato batteria, schermo.
// `elapsed` puo' essere > 1 se si e' dormito piu' a lungo (modalita' batteria scarica).
void minuteTick(const rtc_time_t& t) {
  int elapsed = (t.min - lastMinute + 60) % 60;
  lastMinute = t.min;
  if (minutesToSync > -1000) minutesToSync -= elapsed;
  checkDayRollover();
  readSensor();
  updateCharging();
  if (currentSlot() != lastSlot) recordSample();
  int every = lowBattery ? LOW_BATTERY_REFRESH_MIN : 1;
  if (t.min % every == 0) render();
}

#if DEEP_SLEEP
// Durante il deep sleep l'alimentazione principale (GPIO 2) e quella del controller
// e-ink (GPIO 23) vanno mantenute con il "hold", altrimenti la scheda si spegne.
static const gpio_num_t HELD_PINS[] = {(gpio_num_t)M5EPD_MAIN_PWR_PIN,
                                       (gpio_num_t)M5EPD_EXT_PWR_EN_PIN,
                                       (gpio_num_t)M5EPD_EPD_PWR_EN_PIN};

// Inizializzazione leggera dopo il deep sleep: come M5.begin() ma senza lo
// spegnimento/riaccensione dell'e-ink, cosi' l'immagine e il controller restano com'erano.
void wakeInit() {
  for (gpio_num_t p : HELD_PINS) {  // livello alto prima di rilasciare l'hold: niente glitch
    gpio_set_level(p, 1);
    gpio_set_direction(p, GPIO_MODE_OUTPUT);
  }
  gpio_deep_sleep_hold_dis();
  for (gpio_num_t p : HELD_PINS) gpio_hold_dis(p);
  rtc_gpio_deinit((gpio_num_t)M5EPD_KEY_PUSH_PIN);
  pinMode(M5EPD_KEY_LEFT_PIN, INPUT);
  pinMode(M5EPD_KEY_PUSH_PIN, INPUT);
  pinMode(M5EPD_KEY_RIGHT_PIN, INPUT);

  M5.EPD.begin(M5EPD_SCK_PIN, M5EPD_MOSI_PIN, M5EPD_MISO_PIN, M5EPD_CS_PIN,
               M5EPD_BUSY_PIN);
  M5.EPD.SetRotation(0);
  Wire.begin(21, 22, (uint32_t)400000U);
  M5.BatteryADCBegin();
}

// Dorme fino al prossimo aggiornamento dello schermo (inizio del prossimo minuto, o del
// prossimo multiplo di LOW_BATTERY_REFRESH_MIN con batteria scarica). Si sveglia anche
// con il tasto centrale. Non ritorna: al risveglio riparte setup().
void deepSleepUntilNextRefresh() {
  rtc_time_t t;
  M5.RTC.getTime(&t);
  int every = lowBattery ? LOW_BATTERY_REFRESH_MIN : 1;
  int mins = every - (t.min % every);
  uint64_t ms = ((uint64_t)mins * 60 - t.sec) * 1000ULL + 100;

  M5.EPD.StandBy();
  esp_sleep_enable_timer_wakeup(ms * 1000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)M5EPD_KEY_PUSH_PIN, 0);
  for (gpio_num_t p : HELD_PINS) gpio_hold_en(p);
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}
#endif

// Tra un minuto e l'altro non c'e' nulla da fare: si dorme fino all'inizio del
// minuto successivo. Il tasto centrale (GPIO 38, attivo basso) sveglia subito;
// finche' e' premuto non si dorme, cosi' la pressione lunga viene rilevata.
void idleWait() {
#if DEEP_SLEEP
  if (digitalRead(M5EPD_KEY_PUSH_PIN) == LOW) {
    delay(30);
    return;
  }
  deepSleepUntilNextRefresh();
#elif LIGHT_SLEEP
  if (digitalRead(M5EPD_KEY_PUSH_PIN) == LOW) {
    delay(30);
    return;
  }
  rtc_time_t t;
  M5.RTC.getTime(&t);
  uint32_t ms = (60 - t.sec) * 1000UL + 100;
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  gpio_wakeup_enable((gpio_num_t)M5EPD_KEY_PUSH_PIN, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_light_sleep_start();
#else
  delay(30);
#endif
}

void setup() {
  setCpuFrequencyMhz(CPU_FREQ_MHZ);

#if DEEP_SLEEP
  if (esp_reset_reason() == ESP_RST_DEEPSLEEP) {
    wakeInit();
    M5.RTC.begin();
    M5.SHT30.Begin();
    canvas.createCanvas(W, H);
    initFonts();
    prefs.begin("paperdesk", false);
    loadWifi();
    readSensor();

    rtc_time_t t;
    M5.RTC.getTime(&t);
    // il timer di risveglio e' impreciso: se ci si sveglia un attimo prima del cambio
    // di minuto, si attende invece di tornare a dormire
    if (t.min == lastMinute && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
      for (int i = 0; i < 50 && t.min == lastMinute; i++) {
        delay(100);
        M5.RTC.getTime(&t);
      }
    }
    if (t.min != lastMinute) minuteTick(t);
    return;
  }
#endif

  // tocco, SD e seriale non sono usati: lasciarli spenti risparmia corrente
  M5.begin(false, false, false, true, true);
  M5.EPD.SetRotation(0);  // 0 = orizzontale 960x540 (90 sarebbe verticale)
  M5.EPD.Clear(true);
  M5.RTC.begin();
  M5.SHT30.Begin();

  canvas.createCanvas(W, H);
  initFonts();

  loadHistory();
  loadWifi();
  readSensor();
  updateCharging();

  // primo avvio senza credenziali: propone la configurazione (una sola volta)
  if (wifiSsid.length() == 0 && !prefs.getBool("wifiAsked", false)) {
    prefs.putBool("wifiAsked", true);
    runWifiSetup(3UL * 60 * 1000);
  }

  // schermata subito visibile con l'icona di sincronizzazione attiva
  syncing = wifiSsid.length() > 0;
  render(true);
  bool synced = ensureTime();
  syncing = false;
  scheduleSync(synced);
  checkDayRollover();

  rtc_time_t t;
  M5.RTC.getTime(&t);
  lastMinute = t.min;

  recordSample();
  render(true);
}

void loop() {
  M5.update();
  if (M5.BtnP.pressedFor(2000)) openWifiSetup();
  if (syncDue()) syncClock();

  // controlla il minuto dell'RTC una volta al secondo
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck > 1000) {
    lastCheck = millis();
    rtc_time_t t;
    M5.RTC.getTime(&t);
    if (t.min != lastMinute) minuteTick(t);
  }
  idleWait();
}
