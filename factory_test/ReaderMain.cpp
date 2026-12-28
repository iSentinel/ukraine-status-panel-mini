// ReaderMain.cpp — copy the flash of a panel with factory firmware V9.0.50.
//
// A test program (README.md in this folder), not a part of any release. It
// is installed through the update page of the factory firmware or of USP Mini
// and does this:
//   1. joins the home Wi-Fi: the one in /config.json of the factory storage
//      (flash 0x100000 to 0x3FA000), or the one saved in the chip, or the one
//      built into this program. If none works, it opens the network
//      USP-mini-Loader with the loader's page;
//   2. gives the whole flash as raw bytes (GET /flash), so a computer can
//      keep a full copy;
//   3. writes the storage back, one sector of 4096 bytes at a time
//      (POST /store);
//   4. installs another firmware (POST /update, as the loader does), so the
//      factory firmware can be put back.
// Without a /store request it writes only below 0x100000: a SHA-256 taken
// before and after the search shows that the storage stays as it was.
// The copy holds the Wi-Fi password, so /flash and /reader need a key.
#include <Arduino.h>
#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <bearssl/bearssl_hash.h>
#include "LoaderConfig.h"
#include "LoaderInstall.h"
#include "LoaderScreen.h"
#include "LoaderUpload.h"
#include "BoardTarget.h"
#include "ImageTarget.h"
#include "ReaderKey.h"     // made by "circle.py prepare", never committed
#include "loader_page.h"
extern "C" {
#include <user_interface.h>
}

namespace {

constexpr uint32_t kFlash = 0x400000, kStoreStart = 0x100000, kStoreEnd = 0x3FB000;
constexpr uint32_t kJoinMs = 40000;     // to join a Wi-Fi
constexpr uint32_t kLostMs = 180000;    // without Wi-Fi before a restart
constexpr uint32_t kRtcWord = 64;       // memory that survives a restart
constexpr uint32_t kSearching = 0x52454144;

struct Network {
  char name[33];
  char password[65];
};
Network g_file, g_chip, g_typed;
String g_shaBefore, g_shaAfter;
const char* g_joined = "";      // which of the networks worked
bool g_mounted = false, g_found = false, g_skipped = false, g_ask = false;
uint32_t g_fileSize = 0, g_seen = 0;

ESP8266WebServer server(80);
DNSServer dns;

// SHA-256 of the storage as hex.
String storeSha() {
  br_sha256_context sha;
  br_sha256_init(&sha);
  static uint8_t buf[1024];
  for (uint32_t at = kStoreStart; at < kStoreEnd; at += sizeof(buf)) {
    if (!ESP.flashRead(at, buf, sizeof(buf))) return "unreadable";
    br_sha256_update(&sha, buf, sizeof(buf));
    if (!(at & 0x3FFF)) yield();
  }
  uint8_t digest[32];
  br_sha256_out(&sha, digest);
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return hex;
}

// Read name and password from /config.json of the factory firmware.
void readConfigFile() {
  LittleFSConfig config(false);   // false: never format
  LittleFS.setConfig(config);
  g_mounted = LittleFS.begin();
  if (!g_mounted) return;
  File file = LittleFS.open("/config.json", "r");
  if (!file) return;
  g_found = true;
  g_fileSize = file.size();
  JsonDocument doc;
  if (g_fileSize > 512 || deserializeJson(doc, file)) return;
  strlcpy(g_file.name, doc["a"] | "", sizeof(g_file.name));
  strlcpy(g_file.password, doc["p"] | "", sizeof(g_file.password));
}

// Search the storage once. If the search itself crashed the program, the
// mark is still there after the restart and the search is left out.
void searchStore() {
  uint32_t mark = 0, none = 0, searching = kSearching;
  ESP.rtcUserMemoryRead(kRtcWord, &mark, sizeof(mark));
  g_skipped = mark == kSearching;
  if (g_skipped) return;
  g_shaBefore = storeSha();
  ESP.rtcUserMemoryWrite(kRtcWord, &searching, sizeof(searching));
  readConfigFile();
  ESP.rtcUserMemoryWrite(kRtcWord, &none, sizeof(none));
  g_shaAfter = storeSha();
}

void readChip() {
  station_config saved{};
  if (!wifi_station_get_config_default(&saved)) return;
  memcpy(g_chip.name, saved.ssid, sizeof(saved.ssid));
  memcpy(g_chip.password, saved.password, sizeof(saved.password));
}

bool join(const Network& net, const char* which) {
  if (!net.name[0]) return false;
  loader::screenStep("JOINING WI-FI", which);
  WiFi.persistent(false);   // never change what the chip has saved
  WiFi.mode(WIFI_STA);
  WiFi.begin(net.name, net.password);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > kJoinMs) { WiFi.disconnect(); return false; }
    delay(100);
  }
  g_joined = which;
  g_seen = millis();
  loader::screenStep("READER", WiFi.localIP().toString().c_str());
  return true;
}

// The home Wi-Fi built into this program: after USP Mini neither the factory
// storage nor the chip holds it.
bool joinBuiltIn() {
  static const Network builtIn = {READER_NAME, READER_PASSWORD};
  return join(builtIn, "BUILT IN");
}

void openOwnNetwork() {
  const IPAddress ip(192, 168, 4, 1);
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(loader::kNetwork)) { delay(5000); ESP.restart(); }
  dns.start(53, "*", ip);
  loader::screenHome();
}

bool allowed() {
  if (server.arg("key") == READER_KEY) return true;
  server.send(403, "text/plain", "key");
  return false;
}

void sendPage() {
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html", reinterpret_cast<const char*>(LOADER_HTML_GZ), LOADER_HTML_GZ_LEN);
}

// Facts for the loader's page.
void sendInfo() {
  JsonDocument info;
  info["version"] = "factory-reader";
  // The mark that USP Mini looks for before it installs a file.
  info["imageTarget"] = targetid::record;
  info["room"] = loader::kRoom;
  info["fault"] = loader::installFault() ? loader::installFault() : "";
  String json;
  serializeJson(info, json);
  server.send(200, "application/json", json);
}

// Add the files of a folder and of the folders in it.
void listFolder(const String& folder, JsonObject files, int depth) {
  Dir dir = LittleFS.openDir(folder);
  while (dir.next()) {
    const String path = folder + dir.fileName();
    if (dir.isDirectory()) {
      if (depth) listFolder(path + "/", files, depth - 1);
    } else {
      files[path] = dir.fileSize();
    }
  }
}

// What was found. Never a name or a password: only yes, no and sizes.
void sendReport() {
  if (!allowed()) return;
  JsonDocument r;
  r["joined"] = g_joined;
  r["searchSkipped"] = g_skipped;
  r["mounted"] = g_mounted;
  r["configFile"] = g_found;
  r["configSize"] = g_fileSize;
  r["fileHasName"] = g_file.name[0] != 0;
  r["fileHasPassword"] = g_file.password[0] != 0;
  r["chipHasName"] = g_chip.name[0] != 0;
  r["chipSameName"] = !strcmp(g_chip.name, g_file.name);
  r["chipSamePassword"] = !strcmp(g_chip.password, g_file.password);
  r["shaBefore"] = g_shaBefore;
  r["shaAfter"] = g_shaAfter;
  r["shaNow"] = storeSha();
  r["restart"] = ESP.getResetInfo();
  r["freeMemory"] = ESP.getFreeHeap();
  if (g_mounted) listFolder("/", r["files"].to<JsonObject>(), 2);
  String json;
  serializeJson(r, json);
  server.send(200, "application/json", json);
}

// Raw bytes of the flash: at and len, both multiples of 1024.
void sendFlash() {
  if (!allowed()) return;
  const uint32_t at = strtoul(server.arg("at").c_str(), nullptr, 0);
  const uint32_t len = strtoul(server.arg("len").c_str(), nullptr, 0);
  if (at >= kFlash || !len || len > kFlash - at || at % 1024 || len % 1024) {
    server.send(400, "text/plain", "range");
    return;
  }
  server.setContentLength(len);
  server.send(200, "application/octet-stream", "");
  static uint8_t buf[1024];
  for (uint32_t done = 0; done < len; done += sizeof(buf)) {
    if (!ESP.flashRead(at + done, buf, sizeof(buf)) ||
        server.client().write(buf, sizeof(buf)) != sizeof(buf)) {
      server.client().stop();   // a short answer: the computer asks again
      return;
    }
    yield();
  }
}

// The value of a hex digit, or -1.
int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// Write one sector of the storage: at, and the 4096 bytes as hex text. The
// sector is read back, so "ok" means that it holds these bytes.
void writeStore() {
  if (!allowed()) return;
  constexpr uint32_t kSector = 4096;
  const uint32_t at = strtoul(server.arg("at").c_str(), nullptr, 0);
  const String& text = server.arg("plain");
  static uint8_t data[kSector], back[256];
  bool good = at >= kStoreStart && at < kStoreEnd && at % kSector == 0 &&
              text.length() == 2 * kSector;
  for (uint32_t i = 0; good && i < kSector; i++) {
    const int high = hexDigit(text[2 * i]), low = hexDigit(text[2 * i + 1]);
    good = high >= 0 && low >= 0;
    data[i] = high << 4 | low;
  }
  if (!good) { server.send(400, "text/plain", "range"); return; }
  good = ESP.flashEraseSector(at / kSector) && ESP.flashWrite(at, data, kSector);
  for (uint32_t i = 0; good && i < kSector; i += sizeof(back))
    good = ESP.flashRead(at + i, back, sizeof(back)) && !memcmp(back, data + i, sizeof(back));
  server.send(good ? 200 : 500, "text/plain", good ? "ok" : "flash");
}

// The loader's page: name and password of the home Wi-Fi.
void askOnline() {
  const String name = server.arg("name"), password = server.arg("password");
  const bool good = name.length() && name.length() < sizeof(g_typed.name) &&
                    password.length() < sizeof(g_typed.password);
  if (good) {
    strcpy(g_typed.name, name.c_str());
    strcpy(g_typed.password, password.c_str());
    g_ask = true;
  }
  server.send(good ? 200 : 400, "text/plain", good ? "ok" : "wifi-form");
}

void joinTyped() {
  g_ask = false;
  delay(500);   // let the reply reach the phone
  dns.stop();
  WiFi.softAPdisconnect(true);
  if (!join(g_typed, "TYPED")) openOwnNetwork();
}

void startWeb() {
  server.on("/", HTTP_GET, sendPage);
  server.on("/update", HTTP_GET, sendPage);
  server.on("/info", HTTP_GET, sendInfo);
  server.on("/reader", HTTP_GET, sendReport);
  server.on("/flash", HTTP_GET, sendFlash);
  server.on("/store", HTTP_POST, writeStore);
  server.on("/online", HTTP_POST, askOnline);
  server.on("/update", HTTP_POST, [] { loader::uploadFinish(server); },
            [] { loader::uploadPiece(server); });
  server.onNotFound([] {
    server.sendHeader("Location", "http://" + server.client().localIP().toString() + "/");
    server.send(302, "text/plain", "");
  });
  server.begin();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  loader::screenBegin();
  loader::screenStep("READING", "THE STORAGE");
  readChip();
  searchStore();
  if (!join(g_file, "FROM FILE") && !join(g_chip, "FROM CHIP") && !joinBuiltIn()) openOwnNetwork();
  startWeb();
}

void loop() {
  dns.processNextRequest();
  server.handleClient();
  if (g_ask) joinTyped();
  if (WiFi.getMode() != WIFI_STA || WiFi.status() == WL_CONNECTED) g_seen = millis();
  if (millis() - g_seen > kLostMs) ESP.restart();
}
