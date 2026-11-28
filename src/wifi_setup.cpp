#include "wifi_setup.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <M5EPD.h>
#include "display.h"
#include "net.h"
#include "storage.h"

static const char* AP_SSID = "PaperDesk";

static WebServer webServer(80);
static DNSServer dnsServer;
static String netOptions;
static bool setupDone = false;

static String htmlEscape(const String& s) {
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

static String pageHead() {
  return F("<!doctype html><html><head><meta charset=utf-8>"
           "<meta name=viewport content='width=device-width,initial-scale=1'>"
           "<title>PaperDesk</title><style>"
           "body{font-family:sans-serif;max-width:420px;margin:24px auto;padding:0 16px}"
           "input,button{width:100%;box-sizing:border-box;font-size:18px;padding:10px;margin:6px 0 14px}"
           "button{background:#222;color:#fff;border:0;border-radius:6px}"
           "button.s{background:#999}</style></head><body><h2>PaperDesk - WiFi</h2>");
}

static void handleRoot() {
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

static void handleSave() {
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

static void handleForget() {
  wifiSsid = "";
  wifiPass = "";
  prefs.putString("ssid", "");
  prefs.putString("pass", "");
  webServer.send(200, "text/html",
                 pageHead() + F("<p>Rete dimenticata.</p></body></html>"));
  setupDone = true;
}

static void drawSetupScreen(const char* apPass) {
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
  pushScreen(true);
}

bool runWifiSetup(uint32_t timeoutMs) {
  ensureAllFonts();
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
