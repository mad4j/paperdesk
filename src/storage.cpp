#include "storage.h"

Preferences prefs;

void storageBegin() {
  prefs.begin("paperdesk", false);
  // lo storico di temperatura e umidita' non esiste piu': libera lo spazio occupato
  prefs.remove("hist");
  prefs.remove("hist2");
}
