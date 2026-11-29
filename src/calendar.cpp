// Calendario: titolo con la data completa e, sotto, la festivita' o il santo del
// giorno; poi il mese corrente (settimane da lunedi') piu' la settimana precedente e
// la successiva in tono attenuato. Il giorno di oggi e' cerchiato e le festivita'
// italiane hanno uno sfondo grigio (il cerchio si sovrappone allo sfondo).

#include "ui.h"
#include <M5EPD.h>
#include "display.h"

static const char* MONTH_NAMES[] = {"Gennaio", "Febbraio", "Marzo",     "Aprile",
                                    "Maggio",  "Giugno",   "Luglio",    "Agosto",
                                    "Settembre", "Ottobre", "Novembre", "Dicembre"};
static const char* WEEKDAYS[] = {"Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};
static const char* WEEKDAYS_FULL[] = {"Luned\u00EC", "Marted\u00EC", "Mercoled\u00EC", "Gioved\u00EC",
                                      "Venerd\u00EC", "Sabato", "Domenica"};

// Giorni dall'epoca (1970-01-01) di una data del calendario gregoriano.
static int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int32_t era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

static void civilFromDays(int32_t z, int& y, int& m, int& d) {
  z += 719468;
  int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  int doe = z - era * 146097;
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  y = yoe + era * 400;
  int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y += m <= 2;
}

static int daysInMonth(int y, int m) {
  return (int)(daysFromCivil(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - daysFromCivil(y, m, 1));
}

// Pasqua (calendario gregoriano, algoritmo di Meeus/Jones/Butcher).
static int32_t easterDays(int y) {
  int a = y % 19, b = y / 100, c = y % 100;
  int d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30;
  int i = c / 4, k = c % 4;
  int l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  int month = (h + l - 7 * m + 114) / 31;
  int day = (h + l - 7 * m + 114) % 31 + 1;
  return daysFromCivil(y, month, day);
}

// Festivita' nazionali italiane, Pasqua e Lunedi' dell'Angelo comprese: il nome, o
// nullptr se il giorno non e' festivo.
static const char* holidayName(int32_t days, int y, int m, int d) {
  static const struct { uint8_t d, m; const char* name; } FIXED[] = {
      {1, 1, "Capodanno"},          {6, 1, "Epifania"},
      {25, 4, "Festa della Liberazione"}, {1, 5, "Festa del Lavoro"},
      {2, 6, "Festa della Repubblica"},   {15, 8, "Ferragosto"},
      {4, 10, "San Francesco d'Assisi"},  {1, 11, "Ognissanti"},
      {8, 12, "Immacolata Concezione"},
      {25, 12, "Natale"},           {26, 12, "Santo Stefano"}};
  for (const auto& f : FIXED) {
    if (d == f.d && m == f.m) return f.name;
  }
  int32_t easter = easterDays(y);
  if (days == easter) return "Pasqua";
  if (days == easter + 1) return "Luned\u00EC dell'Angelo";
  return nullptr;
}

// Santo del giorno (calendario liturgico italiano), indicizzato per [mese - 1][giorno - 1].
static const char* const SAINTS[12][31] = {
    {"Maria Madre di Dio", "Santi Basilio e Gregorio", "Santissimo Nome di Ges\u00F9",
     "Sant'Angela da Foligno", "Sant'Edoardo", "Epifania", "San Raimondo", "San Severino",
     "San Giuliano", "Sant'Aldo", "Sant'Igino", "San Modesto", "Sant'Ilario", "San Felice",
     "San Mauro", "San Marcello", "Sant'Antonio abate", "Santa Prisca", "San Mario",
     "San Sebastiano", "Sant'Agnese", "San Vincenzo", "Sant'Emerenziana",
     "San Francesco di Sales", "Conversione di San Paolo", "Santi Timoteo e Tito",
     "Sant'Angela Merici", "San Tommaso d'Aquino", "San Costanzo", "Santa Martina",
     "San Giovanni Bosco"},
    {"Santa Verdiana", "Presentazione del Signore", "San Biagio", "San Gilberto",
     "Sant'Agata", "San Paolo Miki", "San Teodoro", "San Girolamo Emiliani",
     "Santa Apollonia", "Santa Scolastica", "Beata Vergine di Lourdes", "Sant'Eulalia",
     "Santa Fosca", "Santi Cirillo e Metodio", "San Faustino", "Santa Giuliana",
     "Sette Santi Fondatori", "San Simeone", "San Mansueto", "Sant'Eleuterio",
     "San Pier Damiani", "Cattedra di San Pietro", "San Policarpo", "San Mattia",
     "San Cesario", "San Faustiniano", "San Gabriele dell'Addolorata", "San Romano",
     "Sant'Osvaldo"},
    {"Sant'Albino", "San Basileo", "Santa Cunegonda", "San Casimiro",     "Sant'Adriano", "Santa Coletta", "Sante Perpetua e Felicit\u00E0", "San Giovanni di Dio",
     "Santa Francesca Romana", "San Simplicio", "San Costantino", "San Luigi Orione",
     "Sant'Eufrasia", "Santa Matilde", "Santa Luisa de Marillac", "Sant'Eriberto",
     "San Patrizio", "San Cirillo di Gerusalemme", "San Giuseppe", "Santa Claudia",
     "San Benedetto", "Santa Lea", "San Turibio", "San Romolo", "Annunciazione del Signore",
     "Sant'Emanuele", "Sant'Augusto", "San Castore", "San Secondo", "Sant'Amedeo",
     "San Beniamino"},
    {"Sant'Ugo", "San Francesco da Paola", "San Riccardo", "Sant'Isidoro",
     "San Vincenzo Ferrer", "San Guglielmo", "San Giovanni Battista de La Salle",
     "Sant'Alberto", "Santa Maria di Cleofa", "San Terenzio", "San Stanislao", "San Zeno",
     "San Martino I", "Sant'Abbondio", "Sant'Annibale", "Santa Bernadette", "Sant'Aniceto",
     "San Galdino", "San Leone IX", "Sant'Adalgisa", "Sant'Anselmo", "San Leonida",
     "San Giorgio", "San Fedele da Sigmaringen", "San Marco evangelista", "San Marcellino",
     "Santa Zita", "San Pietro Chanel", "Santa Caterina da Siena", "San Pio V"},
    {"San Giuseppe lavoratore", "Sant'Atanasio", "Santi Filippo e Giacomo", "San Floriano",
     "San Gottardo", "San Domenico Savio", "Santa Flavia", "Beata Vergine di Pompei",
     "San Pacomio", "San Giobbe", "San Fabio", "Santi Nereo e Achilleo",
     "Beata Vergine di Fatima", "San Mattia", "San Torquato", "San Ubaldo",
     "San Pasquale Baylon", "San Giovanni I", "San Pietro Celestino",
     "San Bernardino da Siena", "San Vittorio", "Santa Rita da Cascia", "San Desiderio",
     "Maria Ausiliatrice", "San Beda", "San Filippo Neri", "Sant'Agostino di Canterbury",
     "San Germano", "San Massimino", "Santa Giovanna d'Arco", "Visitazione della Beata Vergine"},
    {"San Giustino", "San Marcellino", "San Carlo Lwanga", "San Quirino", "San Bonifacio",
     "San Norberto", "San Roberto", "San Medardo", "Sant'Efrem", "San Getulio", "San Barnaba",
     "San Guido", "Sant'Antonio di Padova", "Sant'Eliseo", "San Vito", "Sant'Aureliano",
     "San Raniero", "San Gregorio Barbarigo", "San Romualdo", "San Silverio",
     "San Luigi Gonzaga", "San Paolino da Nola", "San Giuseppe Cafasso",
     "Nativit\u00E0 di San Giovanni Battista", "San Guglielmo da Vercelli", "San Vigilio",
     "San Cirillo d'Alessandria", "Sant'Ireneo", "Santi Pietro e Paolo",
     "Santi Primi Martiri della Chiesa"},
    {"Sant'Aronne", "Sant'Ottone", "San Tommaso apostolo", "Sant'Elisabetta del Portogallo",
     "Sant'Antonio Maria Zaccaria", "Santa Maria Goretti", "San Claudio", "Sant'Adriano III",
     "Santa Veronica Giuliani", "Santa Felicita", "San Benedetto da Norcia", "San Fortunato",
     "Sant'Enrico", "San Camillo de Lellis", "San Bonaventura", "Beata Vergine del Carmelo",
     "Sant'Alessio", "San Federico", "San Simmaco", "Sant'Elia", "San Lorenzo da Brindisi",
     "Santa Maria Maddalena", "Santa Brigida", "Santa Cristina", "San Giacomo apostolo",
     "Santi Gioacchino e Anna", "San Pantaleone", "San Nazario", "Santa Marta",
     "San Pietro Crisologo", "Sant'Ignazio di Loyola"},
    {"Sant'Alfonso Maria de Liguori", "Sant'Eusebio", "Santa Lidia",
     "San Giovanni Maria Vianney", "Dedicazione di Santa Maria Maggiore",
     "Trasfigurazione del Signore", "San Gaetano", "San Domenico",
     "Santa Teresa Benedetta della Croce", "San Lorenzo", "Santa Chiara",
     "Santa Giovanna Francesca de Chantal", "Sant'Ippolito", "San Massimiliano Kolbe",
     "Assunzione di Maria", "San Rocco", "San Giacinto", "Sant'Elena", "San Giovanni Eudes",
     "San Bernardo", "San Pio X", "Beata Vergine Regina", "Santa Rosa da Lima",
     "San Bartolomeo", "San Ludovico", "Sant'Alessandro", "Santa Monica", "Sant'Agostino",
     "Martirio di San Giovanni Battista", "San Felice", "San Raimondo Nonnato"},
    {"Sant'Egidio", "Sant'Elpidio", "San Gregorio Magno", "Santa Rosalia",
     "Santa Teresa di Calcutta", "San Zaccaria", "Santa Regina", "Nativit\u00E0 di Maria",
     "San Pietro Claver", "San Nicola da Tolentino", "San Proto", "Santissimo Nome di Maria",
     "San Giovanni Crisostomo", "Esaltazione della Santa Croce", "Beata Vergine Addolorata",
     "Santi Cornelio e Cipriano", "San Roberto Bellarmino", "San Giuseppe da Copertino",
     "San Gennaro", "Santi Andrea Kim e compagni", "San Matteo", "San Maurizio",
     "San Pio da Pietrelcina", "Beata Vergine della Mercede", "San Cleofa",
     "Santi Cosma e Damiano", "San Vincenzo de' Paoli", "San Venceslao",
     "Santi Michele, Gabriele e Raffaele", "San Girolamo"},
    {"Santa Teresa di Lisieux", "Santi Angeli Custodi", "San Gerardo", "San Francesco d'Assisi",
     "San Placido", "San Bruno", "Beata Vergine del Rosario", "Santa Pelagia", "San Dionigi",
     "San Daniele Comboni", "San Giovanni XXIII", "San Serafino", "Sant'Edoardo",
     "San Callisto I", "Santa Teresa d'Avila", "Santa Edvige", "Sant'Ignazio di Antiochia",
     "San Luca", "San Paolo della Croce", "Santa Irene", "Sant'Orsola", "San Giovanni Paolo II",
     "San Giovanni da Capestrano", "Sant'Antonio Maria Claret", "San Crispino",
     "Sant'Evaristo", "San Fiorenzo", "Santi Simone e Giuda", "San Narciso", "San Germano",
     "San Quintino"},
    {"Tutti i Santi", "Commemorazione dei defunti", "San Martino de Porres",
     "San Carlo Borromeo", "San Zaccaria", "San Leonardo", "Sant'Ernesto", "San Goffredo",
     "Dedicazione della Basilica Lateranense", "San Leone Magno", "San Martino di Tours",
     "San Giosafat", "Sant'Omobono", "San Giocondo", "Sant'Alberto Magno",
     "Santa Margherita di Scozia", "Santa Elisabetta d'Ungheria", "San Romano",
     "Santa Matilde", "Sant'Edmondo", "Presentazione di Maria", "Santa Cecilia",
     "San Clemente", "Sant'Andrea Dung-Lac", "Santa Caterina d'Alessandria", "San Corrado",
     "San Virgilio", "San Giacomo della Marca", "San Saturnino", "Sant'Andrea apostolo"},
    {"Sant'Eligio", "Santa Bibiana", "San Francesco Saverio", "Santa Barbara", "San Saba",
     "San Nicol\u00F2", "Sant'Ambrogio", "Immacolata Concezione", "San Juan Diego",
     "Beata Vergine di Loreto", "San Damaso", "Beata Vergine di Guadalupe", "Santa Lucia",
     "San Giovanni della Croce", "Santa Virginia", "Santa Adelaide", "San Lazzaro",
     "San Graziano", "San Dario", "San Liberato", "San Pietro Canisio",
     "Santa Francesca Cabrini", "San Giovanni da Kety", "Santa Irma", "Natale del Signore",
     "Santo Stefano", "San Giovanni apostolo", "Santi Innocenti", "San Tommaso Becket",
     "Sant'Eugenio", "San Silvestro"}};

void drawCalendar(int px, int py, int pw, int ph) {
  rtc_date_t today;
  M5.RTC.getDate(&today);
  const int32_t todayDays = daysFromCivil(today.year, today.mon, today.day);

  drawPanel(px, py, pw, ph);

  char buf[32];
  snprintf(buf, sizeof(buf), "%s %d %s %d", WEEKDAYS_FULL[(todayDays + 3) % 7], (int)today.day,
           MONTH_NAMES[(today.mon + 11) % 12], (int)today.year);
  drawText(buf, px + 22, py + 14, TL_DATUM, FS_TITLE, C_TEXT, C_PANEL);

  // sotto il titolo: la festivita' di oggi o, in sua assenza, il santo del giorno
  const char* todayHoliday = holidayName(todayDays, today.year, today.mon, today.day);
  const char* subtitle = todayHoliday ? todayHoliday : SAINTS[(today.mon + 11) % 12][(today.day + 30) % 31];
  drawText(subtitle, px + 22, py + 52, TL_DATUM, FS_LABEL, todayHoliday ? C_TEXT : C_TEXT_SOFT,
           C_PANEL);

  // prima riga = settimana che precede il mese, ultima = settimana che lo segue
  const int32_t first = daysFromCivil(today.year, today.mon, 1);
  const int32_t last = first + daysInMonth(today.year, today.mon) - 1;
  const int32_t start = first - (first + 3) % 7 - 7;  // (giorni + 3) % 7: 0 = lunedi'
  const int32_t end = last + (6 - (last + 3) % 7) + 7;
  const int rows = (int)(end - start + 1) / 7;

  const int colW = (pw - 30) / 7;
  const int x0 = px + 15;
  const int headY = py + 88;
  for (int c = 0; c < 7; c++) {
    drawText(WEEKDAYS[c], x0 + c * colW + colW / 2, headY, TC_DATUM, FS_SMALL, C_TEXT_SOFT, C_PANEL);
  }
  canvas.drawFastHLine(px + 20, headY + 26, pw - 40, C_GRID);

  const int gridY = headY + 32;
  const int rowH = min(40, (py + ph - 12 - gridY) / rows);
  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < 7; c++) {
      int32_t days = start + r * 7 + c;
      int y, m, d;
      civilFromDays(days, y, m, d);

      const bool inMonth = days >= first && days <= last;
      const bool isToday = days == todayDays;
      const bool holiday = holidayName(days, y, m, d) != nullptr;

      const int cx = x0 + c * colW + colW / 2;
      const int top = gridY + r * rowH;
      uint8_t fg = inMonth ? C_TEXT : (holiday ? C_TEXT_SOFT : C_BAR_PREV);
      uint8_t bg = C_PANEL;
      if (holiday) bg = inMonth ? C_BAR_PREV : C_GRID;
      if (bg != C_PANEL) canvas.fillRoundRect(cx - 22, top + 2, 44, rowH - 4, 8, bg);

      snprintf(buf, sizeof(buf), "%d", d);
      drawText(buf, cx, top + (rowH - FS_LABEL) / 2, TC_DATUM, FS_LABEL, fg, bg);

      // cerchio attorno al giorno corrente: si sovrappone allo sfondo delle festivita'
      if (isToday) {
        const int cy = top + rowH / 2 - FS_LABEL * 14 / 100;  // le cifre stanno sopra il centro del corpo
        const int radius = min(colW / 2 - 4, rowH * 2 / 3);  // puo' sconfinare nelle righe vicine
        for (int t = 0; t < 3; t++) canvas.drawCircle(cx, cy, radius - t, C_TEXT);
      }
    }
  }
}

// Calendario annuale per il canvas verticale (H x W): una griglia 3 x 5 con l'anno nella
// prima casella, poi dicembre dell'anno prima, i dodici mesi e gennaio dell'anno dopo.
// I due mesi fuori anno sono attenuati.
void drawYearCalendar() {
  static const char INITIALS[] = {'L', 'M', 'M', 'G', 'V', 'S', 'D'};
  rtc_date_t today;
  M5.RTC.getDate(&today);
  const int year = today.year;
  const int32_t todayDays = daysFromCivil(year, today.mon, today.day);

  const int margin = 6, slotW = (H - 2 * margin) / 3, slotH = W / 5;
  const int cw = (slotW - 6 - 8) / 7;  // larghezza di una colonna di giorni
  char buf[32];

  snprintf(buf, sizeof(buf), "%d", year);
  drawText(buf, margin + slotW / 2, slotH / 2, MC_DATUM, FS_VALUE, C_TEXT, 0);

  for (int i = 0; i < 14; i++) {
    const bool dim = i == 0 || i == 13;
    const int y = i == 0 ? year - 1 : (i == 13 ? year + 1 : year);
    const int m = i == 0 ? 12 : (i == 13 ? 1 : i);

    const int px = margin + ((i + 1) % 3) * slotW + 3, py = ((i + 1) / 3) * slotH + 4;
    const int pw = slotW - 6, ph = slotH - 8;
    if (dim) canvas.drawRoundRect(px, py, pw, ph, 10, C_GRID);
    else drawPanel(px, py, pw, ph);
    const uint8_t panel = dim ? 0 : C_PANEL;

    if (dim) snprintf(buf, sizeof(buf), "%.3s %d", MONTH_NAMES[m - 1], y);
    else snprintf(buf, sizeof(buf), "%s", MONTH_NAMES[m - 1]);
    drawText(buf, px + 10, py + 6, TL_DATUM, FS_LABEL, dim ? C_BAR_PREV : C_TEXT, panel);

    const int x0 = px + 4;
    const int headY = py + 34;
    for (int c = 0; c < 7; c++) {
      char s[2] = {INITIALS[c], 0};
      drawText(s, x0 + c * cw + cw / 2, headY, TC_DATUM, FS_MINI, dim ? C_BAR_PREV : C_TEXT_SOFT,
               panel);
    }

    const int gridY = headY + FS_MINI + 2;
    const int rowH = (py + ph - 4 - gridY) / 6;
    const int32_t first = daysFromCivil(y, m, 1);
    const int count = daysInMonth(y, m);
    const int offset = (int)((first + 3) % 7);
    for (int d = 1; d <= count; d++) {
      const int cell = offset + d - 1;
      const int cx = x0 + (cell % 7) * cw + cw / 2;
      const int top = gridY + (cell / 7) * rowH;
      const int32_t days = first + d - 1;
      const bool holiday = holidayName(days, y, m, d) != nullptr;

      uint8_t fg = dim ? C_BAR_PREV : C_TEXT, bg = panel;
      if (holiday) {
        bg = dim ? C_PANEL : C_BAR_PREV;
        if (dim) fg = C_TEXT_SOFT;
        canvas.fillRoundRect(cx - cw / 2 + 1, top + 1, cw - 2, rowH - 2, 5, bg);
      }
      snprintf(buf, sizeof(buf), "%d", d);
      drawText(buf, cx, top + (rowH - FS_MINI) / 2, TC_DATUM, FS_MINI, fg, bg);

      if (days == todayDays) {
        const int cy = top + rowH / 2 - FS_MINI * 14 / 100;
        for (int t = 0; t < 2; t++) canvas.drawCircle(cx, cy, 11 - t, C_TEXT);
      }
    }
  }
}
