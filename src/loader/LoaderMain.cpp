// LoaderMain.cpp — start-up and main loop of the loader.
//
// The loader is a small firmware whose only job is to install another
// firmware file (see README.md in this folder). On start it:
//   1. shows its network, a QR code and its address on the screen;
//   2. opens its own open Wi-Fi network "USP-mini-Loader" (192.168.4.1);
//   3. answers every name lookup in that network with its own address, so a
//      phone that joins the network opens the upload page by itself (a
//      "captive portal", like the sign-in page of a hotel Wi-Fi).
// The loader does not join the home Wi-Fi on purpose: its upload page has
// no password, so it must be reachable only by someone standing next to the
// panel, and the ESP8266 has one radio, so a second network would move the
// loader's own network to another channel and drop the phone.
// The loader never saves anything: the chip's Wi-Fi memory, the settings of
// the main firmware and everything else stay as they are.
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include "config.h"
#include "LoaderConfig.h"
#include "LoaderScreen.h"
#include "LoaderUpload.h"
#include "loader_page.h"

namespace {

ESP8266WebServer server(80);
DNSServer dns;

// Open our own network. Without it nobody can reach the loader, so a
// failure shows a message and restarts the panel to try again.
void startWifi() {
  WiFi.persistent(false);   // never change what the chip has saved
  const IPAddress ip(loader::kApIp[0], loader::kApIp[1], loader::kApIp[2], loader::kApIp[3]);
  WiFi.mode(WIFI_AP);
  const bool up = WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0)) &&
                  WiFi.softAP(loader::kNetwork);
  if (!up) {
    Serial.println(F("[loader] own Wi-Fi did not start, restarting"));
    loader::screenNoWifi();
    delay(5000);
    ESP.restart();
  }
  dns.start(53, "*", ip);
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
           (unsigned)loader::kRoom);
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
  loader::screenHome();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
}
