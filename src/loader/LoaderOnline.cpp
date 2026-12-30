// LoaderOnline.cpp — see LoaderOnline.h.
#include "LoaderOnline.h"
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <memory>
#include <new>
#include "FactoryFile.h"
#include "LoaderBody.h"
#include "LoaderConfig.h"
#include "LoaderFactory.h"
#include "LoaderInstall.h"
#include "LoaderRelease.h"
#include "LoaderRetry.h"
#include "LoaderScreen.h"
#include "MiniTrust.h"   // kWeatherRoots: the certificates for GitHub
#include "config.h"      // NTP_SERVER1, NTP_SERVER2
extern "C" {
#include <user_interface.h>   // wifi_station_get_config_default()
}

namespace loader {

namespace {

constexpr uint32_t kJoinMs = 30000;        // to join the home Wi-Fi
constexpr uint32_t kTimeMs = 20000;        // to get the time
constexpr uint16_t kSilenceMs = 15000;     // longest wait for the next bytes
constexpr BodyLimits kListLimits = {kSilenceMs, 30000};
constexpr BodyLimits kFileLimits = {kSilenceMs, 300000};
constexpr time_t kTimeIsSet = 1700000000;  // any later time came from the net
// GitHub sends TLS records of up to 16 KB; they must fit whole.
constexpr int kTlsReceive = 16384, kTlsSend = 512;
// Free memory a connection needs: the two buffers, about 6 KB for the
// calculations, 6 KB for the certificates, 4 KB for writing the flash. The
// largest free block must hold the receive buffer with its 325 extra bytes.
constexpr uint32_t kNeedFree = 34000, kNeedBlock = 17000;
// The mark of lookForFactoryFile(): a word of the memory that survives a
// restart (words 0 to 31 belong to the installation) and its value.
constexpr uint32_t kLookingWord = 32, kLooking = 0x4C4F4F4B;

Network g_saved;   // found on the panel, later the one that worked
Network g_home;    // asked for on the page
bool g_asked = false;

bool joinHome() {
  screenStep("JOINING WI-FI", g_home.name);
  WiFi.mode(WIFI_STA);
  WiFi.begin(g_home.name, g_home.password);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > kJoinMs) return false;
    delay(100);
  }
  return true;
}

// The certificate check compares dates, so the clock must be right.
bool waitForTime() {
  screenStep("READING THE TIME", "");
  configTime(0, 0, NTP_SERVER1, NTP_SERVER2);
  const uint32_t start = millis();
  while (time(nullptr) < kTimeIsSet) {
    if (millis() - start > kTimeMs) return false;
    delay(100);
  }
  return true;
}

// Ask for `url`. True when the answer is 200 with a size from 1 to `most`.
bool openUrl(HTTPClient& http, WiFiClient& tls, const char* url, uint32_t most) {
  http.setTimeout(kSilenceMs);
  http.useHTTP10(true);   // the plain body, not cut into chunks
  if (!http.begin(tls, url)) return false;
  const int status = http.GET();
  const int size = http.getSize();
  Serial.printf("[loader] %s: %d, %d bytes\n", url, status, size);
  return status == HTTP_CODE_OK && size > 0 && uint32_t(size) <= most;
}

// readBody() with the clock of the chip.
template <typename Take>
bool readAnswer(HTTPClient& http, const BodyLimits& limits, Take take) {
  return readBody(http.getStream(), uint32_t(http.getSize()), limits, take,
                  [] { return uint32_t(millis()); }, [] { delay(1); });
}

bool readList(WiFiClient& tls, Release& release) {
  screenStep("LOOKING FOR", "THE LATEST RELEASE");
  HTTPClient http;
  if (!openUrl(http, tls, kListUrl, kListMax)) return false;
  std::unique_ptr<char[]> text(new (std::nothrow) char[kListMax]);
  if (!text) return false;
  size_t length = 0;
  const bool whole = readAnswer(http, kListLimits, [&](uint8_t* data, size_t n) {
    memcpy(text.get() + length, data, n);
    length += n;
    return true;
  });
  http.end();
  JsonDocument list;
  return whole && !deserializeJson(list, text.get(), length) && readRelease(list, kRoom, release);
}

void downloadRelease(WiFiClient& tls, const Release& release) {
  installBegin(release.sha256);
  if (installFault()) return;
  HTTPClient http;
  if (!openUrl(http, tls, release.url, kRoom) ||
      uint32_t(http.getSize()) != release.size ||
      !readAnswer(http, kFileLimits, [&](uint8_t* data, size_t n) {
        installPiece(data, n, release.size);
        return !installFault();
      }))
    return installFail("download");   // keeps an earlier reason
  http.end();
  installFinish();
}

}  // namespace

// The Wi-Fi in the settings file of the factory firmware (LoaderFactory.h).
static bool readFactoryFile() {
  char text[kFactoryFileMost];
  const int length = factoryFileRead("/config.json", text, sizeof(text));
  return length > 0 && factoryNetwork(text, length, g_saved);
}

// Look for the file, but not again if that ever crashes the loader: the mark
// is written before and removed after, and it survives a restart. Without it
// a damaged storage could keep the loader from starting at all.
static bool lookForFactoryFile() {
  uint32_t mark = 0, none = 0, looking = kLooking;
  ESP.rtcUserMemoryRead(kLookingWord, &mark, sizeof(mark));
  if (mark == kLooking) return false;
  ESP.rtcUserMemoryWrite(kLookingWord, &looking, sizeof(looking));
  const bool found = readFactoryFile();
  ESP.rtcUserMemoryWrite(kLookingWord, &none, sizeof(none));
  return found;
}

void onlineReadSaved() {
  if (lookForFactoryFile()) return;
  station_config saved{};
  if (!wifi_station_get_config_default(&saved)) return;
  // The chip keeps both without an end mark when they are of full length.
  memcpy(g_saved.name, saved.ssid, sizeof(saved.ssid));
  memcpy(g_saved.password, saved.password, sizeof(saved.password));
}

// Save the Wi-Fi that worked for the download in the chip: USP Mini takes it
// from there at its first start (src/ChipWifi.h). Only for a release that this
// file has downloaded and checked, right before the restart into it.
static void handOver() {
  if (!g_saved.name[0]) return;
  WiFi.mode(WIFI_STA);   // the chip saves a network only in this mode
  station_config next{};
  memcpy(next.ssid, g_saved.name, sizeof(next.ssid));
  memcpy(next.password, g_saved.password, sizeof(next.password));
  wifi_station_set_config(&next);
}

const char* onlineSavedName() { return g_saved.name; }

bool onlineAsk(const String& name, const String& password) {
  if (!setNetwork(g_home, name.c_str(), password.c_str())) return false;
  if (!password.length() && name == g_saved.name) g_home = g_saved;
  return g_asked = true;
}

bool onlineAsked() { return g_asked; }

static void installRelease() {
  if (ESP.getFreeHeap() < kNeedFree || ESP.getMaxFreeBlockSize() < kNeedBlock)
    return installFail("memory");
  std::unique_ptr<Release> release(new (std::nothrow) Release{});
  if (!release) return installFail("memory");
  BearSSL::X509List roots(kWeatherRoots);
  if (!roots.getCount()) return installFail("memory");
  BearSSL::WiFiClientSecure tls;
  tls.setTrustAnchors(&roots);
  tls.setBufferSizes(kTlsReceive, kTlsSend);
  if (!readList(tls, *release)) return installFail("list");
  Serial.printf("[loader] installing %s, free memory %u\n", release->version, ESP.getFreeHeap());
  downloadRelease(tls, *release);
}

// One try, from joining the Wi-Fi to the checked file in the flash. A later
// one joins again only when the Wi-Fi is gone.
static void tryOnce(bool first) {
  installClear();
  if ((first || WiFi.status() != WL_CONNECTED) && !joinHome()) return installFail("wifi");
  g_saved = g_home;   // it works: this one goes to the panel firmware
  if (!waitForTime()) return installFail("time");
  installRelease();
}

void onlineRun() {
  g_asked = false;
  tryOnce(true);
  for (int tries = 1; worthRetry(installFault(), tries); tries++) {
    char next[16];
    snprintf(next, sizeof(next), "TRY %d OF %d", tries + 1, kTries);
    screenStep("NO CONNECTION", next);
    delay(kRetryPauseMs);
    tryOnce(false);
  }
  if (!installDone()) return;
  screenDone();
  handOver();
  delay(500);
  ESP.restart();
}

}  // namespace loader

// The flash as FactoryFile.c reads it.
extern "C" int factoryFlashRead(uint32_t address, void* out, uint32_t size) {
  return ESP.flashRead(address, static_cast<uint8_t*>(out), size);
}
