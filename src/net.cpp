#include "net.h"
#include <WiFi.h>
#include "config.h"
#include "storage.h"

String wifiSsid;
String wifiPass;
bool wifiLinked = false;
RTC_DATA_ATTR int wifiLastRssi = 0;
SyncTask syncTask = SYNC_NONE;

// Sessione in corso (profondita' > 0) e suo esito.
static int sessionDepth = 0;
static bool sessionFailed = false;

void loadWifi() {
  wifiSsid = prefs.getString("ssid", "");
  wifiPass = prefs.getString("pass", "");
}

static bool waitConnected(uint32_t timeoutMs) {
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) delay(50);
  return WiFi.status() == WL_CONNECTED;
}

// Canale e BSSID dell'ultima connessione sono salvati in NVS: conoscerli evita la
// scansione di tutti i canali, che e' la parte piu' lunga (e piu' costosa) della connessione.
static bool connectNow(uint32_t timeoutMs) {
  setCpuFrequencyMhz(NET_CPU_FREQ_MHZ);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_TX_POWER);

  uint8_t bssid[6];
  int32_t channel = prefs.getInt("wch", 0);
  bool cached = channel > 0 && prefs.getString("wsid", "") == wifiSsid &&
                prefs.getBytes("wbssid", bssid, sizeof(bssid)) == sizeof(bssid);
  bool ok = false;
  if (cached) {
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str(), channel, bssid);
    ok = waitConnected(6000);
    if (!ok) WiFi.disconnect();
  }
  if (!ok) {
    // senza dati salvati o se non hanno funzionato (router cambiato, segnale debole)
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    ok = waitConnected(timeoutMs);
  }

  if (ok) {
    wifiLinked = true;
    wifiLastRssi = WiFi.RSSI();
    const uint8_t* now = WiFi.BSSID();
    if (!cached || channel != WiFi.channel() || memcmp(now, bssid, sizeof(bssid)) != 0) {
      prefs.putInt("wch", WiFi.channel());
      prefs.putBytes("wbssid", now, 6);
      prefs.putString("wsid", wifiSsid);
    }
  }
  return ok;
}

static void shutDown() {
  wifiLinked = false;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  setCpuFrequencyMhz(CPU_FREQ_MHZ);
}

bool wifiConnect(uint32_t timeoutMs) {
  if (wifiSsid.length() == 0) return false;
  if (sessionDepth > 0 && sessionFailed) return false;
  if (WiFi.status() == WL_CONNECTED) return true;
  return connectNow(timeoutMs);
}

void wifiOff() {
  if (sessionDepth > 0) return;
  shutDown();
}

WifiSession::WifiSession(bool enable) : active(enable) {
  if (!active) return;
  sessionDepth++;
  sessionFailed = false;
  connected = wifiConnect();
  sessionFailed = !connected;
}

WifiSession::~WifiSession() {
  if (!active) return;
  if (--sessionDepth == 0) {
    sessionFailed = false;
    shutDown();
  }
}
