// A firmware file sent from a phone to the loader (LoaderUpload.cpp) never
// makes it save the home Wi-Fi: the loader's page is open to anyone near the
// panel, and the file need not be USP Mini.
//
// Build: g++ -std=c++17 -I src -I tests/host_settings tests/test_loader_upload.cpp
#include <ESP8266WiFi.h>
#include <user_interface.h>
#include <cstdio>

#include "../src/loader/LoaderUpload.cpp"

HostSerial Serial;
HostEsp ESP;

static bool g_good = true;   // the file passes the checks

// Stand-ins for the installation and the screen.
namespace loader {
void installBegin(const String&) {}
void installPiece(uint8_t*, size_t, uint32_t) {}
void installFinish() {}
void installFail(const char*) {}
const char* installFault() { return g_good ? nullptr : "crc"; }
bool installDone() { return g_good; }
void screenDone() {}
}  // namespace loader

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Send a file; gives the answer of the page.
static int sendFile(bool good) {
  ESP8266WebServer server;
  g_good = good;
  for (auto status : {UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END}) {
    server.piece.status = status;
    loader::uploadPiece(server);
  }
  loader::uploadFinish(server);
  return server.answered;
}

int main() {
  check("a good file is installed and the panel restarts", sendFile(true) == 200 && ESP.restarts == 1);
  check("the home Wi-Fi is not saved in the chip", hostChipWifiWrites == 0 && !hostChipWifi.ssid[0]);
  check("a bad file does neither",
        sendFile(false) == 400 && ESP.restarts == 1 && hostChipWifiWrites == 0);
  if (failed) std::printf("%d checks failed\n", failed);
  return failed ? 1 : 0;
}
