#include "storage.h"

Preferences prefs;

void storageBegin() {
  prefs.begin("paperdesk", false);
}
