// LoaderMain.cpp — start-up and main loop of the loader.
//
// The loader is a small firmware whose only job is to install another
// firmware file (see README.md in this folder). On start it:
//   1. shows its network, a QR code and its address on the screen;
//   2. opens its own open Wi-Fi network "USP-mini-Loader" (192.168.4.1);
//   3. also joins the home Wi-Fi if one is saved in the chip, for up to
//      20 seconds; without it, only its own network stays;
//   4. answers every name lookup in its own network with its own address,
//      so a phone that joins the network opens the upload page by itself
//      (a "captive portal", like the sign-in page of a hotel Wi-Fi).
// The loader never saves anything: the chip's Wi-Fi memory, the settings of
// the main firmware and everything else stay as they are.
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
extern "C" {
#include <user_interface.h>   // the Wi-Fi settings saved in the chip
}
#include "config.h"
#include "LoaderConfig.h"
#include "LoaderScreen.h"
#include "LoaderUpload.h"
#include "loader_page.h"

namespace {

ESP8266WebServer server(80);
DNSServer dns;

bool g_homeTrying = false;    // still trying to join the home Wi-Fi
bool g_homeShown = false;     // the screen shows the home address

// Open our own network, and try the home Wi-Fi saved in the chip, if any.
void startWifi() {
  WiFi.persistent(false);   // never change what the chip has saved
  const IPAddress ip(loader::kApIp[0], loader::kApIp[1], loader::kApIp[2], loader::kApIp[3]);
  station_config saved{};
  wifi_station_get_config_default(&saved);
  g_homeTrying = saved.ssid[0] != 0;
  WiFi.mode(g_homeTrying ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  WiFi.softAP(loader::kNetwork);
  if (g_homeTrying) {
    Serial.printf("[loader] joining the saved Wi-Fi %s\n", (const char*)saved.ssid);
    WiFi.begin();   // with the network and password saved in the chip
  }
  dns.start(53, "*", ip);
}

// Follow the home Wi-Fi: show its address once joined, give up after a while.
// A station that keeps searching makes the loader's own network unstable.
void watchHomeWifi() {
  if (loader::uploadBusy()) return;   // never disturb a running upload
  const bool joined = WiFi.status() == WL_CONNECTED;
  if (joined != g_homeShown) {
    g_homeShown = joined;
    g_homeTrying = false;
    loader::screenHome(joined ? WiFi.localIP().toString() : String());
  }
  if (g_homeTrying && millis() > loader::kHomeWifiWaitMs) {
    Serial.println("[loader] home Wi-Fi not found, own network only");
    g_homeTrying = false;
    WiFi.mode(WIFI_AP);
  }
}

// The upload page, stored packed (gzip); every browser unpacks it.
void sendPage() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", reinterpret_cast<const char*>(LOADER_HTML_GZ),
                LOADER_HTML_GZ_LEN);
}

// Small facts for the page: version and the largest file that fits.
void sendInfo() {
  char json[96];
  snprintf(json, sizeof(json), "{\"version\":\"%s\",\"room\":%u}", FW_VERSION,
           (unsigned)((ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000));
  server.send(200, "application/json", json);
}

// Any other address (phones test the Internet this way) goes to the page.
void redirectToPage() {
  server.sendHeader("Location", "http://" + server.client().localIP().toString() + "/");
  server.send(302, "text/plain", "");
}

void startWeb() {
  server.on("/", HTTP_GET, sendPage);
  server.on("/update", HTTP_GET, sendPage);
  server.on("/info", HTTP_GET, sendInfo);
  server.on("/update", HTTP_POST, [] { loader::uploadFinish(server); },
            [] { loader::uploadPiece(server); });
  server.onNotFound(redirectToPage);
  server.begin();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.println(F("\n[loader] USP-mini loader " FW_VERSION));
  loader::screenBegin();
  startWifi();
  startWeb();
  loader::screenHome(String());
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  watchHomeWifi();
}
