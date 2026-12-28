// LoaderMain.cpp — start-up and main loop of the loader.
//
// The loader is a small firmware whose only job is to install another
// firmware file (see README.md in this folder). Started right after its own
// installation on a panel with a known home Wi-Fi, it installs the latest
// release at once. Otherwise, or if that fails, it:
//   1. shows its network, a QR code and its address on the screen;
//   2. opens its own open Wi-Fi network "USP-mini-Loader" (192.168.4.1);
//   3. answers every name lookup in that network with its own address, so a
//      phone that joins the network opens the upload page by itself (a
//      "captive portal", like the sign-in page of a hotel Wi-Fi).
//   4. when the page asks for the latest release from the Internet, closes
//      its own network, joins the home Wi-Fi and installs it
//      (LoaderOnline.h); if that fails, its own network comes back.
// The two networks are never open together: the upload page has no
// password, so it must be reachable only by someone standing next to the
// panel, and the ESP8266 has one radio, so a second network would move the
// loader's own network to another channel and drop the phone.
// The loader saves only one thing, and only after it has installed a release
// from the Internet: the home Wi-Fi, for that firmware (LoaderOnline.cpp). The
// settings of the main firmware and everything else stay as they are.
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "LoaderConfig.h"
#include "LoaderInstall.h"
#include "LoaderNetworks.h"
#include "LoaderOnline.h"
#include "LoaderScreen.h"
#include "LoaderUpload.h"
#include "loader_page.h"

namespace {

ESP8266WebServer server(80);
DNSServer dns;

// Look for the Wi-Fi networks around, so that the page can offer a list. It
// takes about two seconds and needs our own network closed: a search moves
// the radio over all channels and would drop the phone. The Wi-Fi library
// keeps the result until scanDelete().
void findNetworks() {
  WiFi.mode(WIFI_STA);
  WiFi.scanNetworks();
}

// Open our own network. Without it nobody can reach the loader, so a
// failure shows a message and restarts the panel to try again.
void startWifi() {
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

// Small facts for the page: version, the largest file that fits, the Wi-Fi
// saved in the chip, why the last installation failed ("" if it did not) and
// the names of the networks found around, the strongest first.
void sendInfo() {
  JsonDocument info;
  info["version"] = FW_VERSION;
  info["room"] = loader::kRoom;
  info["saved"] = loader::onlineSavedName();
  info["fault"] = loader::installFault() ? loader::installFault() : "";
  JsonArray networks = info["networks"].to<JsonArray>();
  uint8_t chosen[loader::kMostNetworks];
  const uint8_t count = loader::chooseNetworks(
      WiFi.scanComplete(), [](int i) { return WiFi.SSID(i); },
      [](int i) { return WiFi.RSSI(i); }, chosen, loader::kMostNetworks);
  for (uint8_t k = 0; k < count; k++) networks.add(WiFi.SSID(chosen[k]));
  String json;
  serializeJson(info, json);
  server.send(200, "application/json", json);
}

// The page asks for the latest release from the Internet. The reply goes
// out first; loop() then does the work.
void askOnline() {
  const bool good = loader::onlineAsk(server.arg("name"), server.arg("password"));
  server.send(good ? 200 : 400, "text/plain", good ? "ok" : "wifi-form");
}

// Close the loader's own network, install, and open it again on failure.
void runOnline() {
  delay(500);   // let the reply reach the phone
  dns.stop();
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.scanDelete();   // the download needs this memory
  loader::onlineRun();
  WiFi.disconnect(true);
  findNetworks();
  startWifi();
  server.begin();
}

// Install the latest release without being asked? Only when the home Wi-Fi is
// known and the loader has just been installed: the old firmware then
// restarted the chip by a command. After the power was switched on, or after a
// crash, the page opens instead, so there is always a way to choose a file.
bool startsAlone() {
  return loader::onlineSavedName()[0] &&
         ESP.getResetInfoPtr()->reason == REASON_SOFT_RESTART;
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
  server.on("/online", HTTP_POST, askOnline);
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
  WiFi.persistent(false);   // never change what the chip has saved
  loader::onlineReadSaved();
  if (startsAlone() && loader::onlineAsk(loader::onlineSavedName(), "")) {
    loader::onlineRun();   // comes back only when it failed
    WiFi.disconnect(true);
  }
  const bool failed = loader::installFault() != nullptr;
  if (!failed) loader::screenStep("LOOKING FOR", "WI-FI NETWORKS");
  findNetworks();
  startWifi();
  startWeb();
  if (!failed) loader::screenHome();   // else the reason stays, with the address
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  if (loader::onlineAsked()) runOnline();
}
