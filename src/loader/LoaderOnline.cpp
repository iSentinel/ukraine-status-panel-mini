// LoaderOnline.cpp — see LoaderOnline.h.
#include "LoaderOnline.h"
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <memory>
#include <new>
#include "LoaderBody.h"
#include "LoaderConfig.h"
#include "LoaderInstall.h"
#include "LoaderRelease.h"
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

struct Network {
  char name[33];
  char password[65];
};
Network g_saved, g_home;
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

void onlineReadSaved() {
  station_config saved{};
  if (!wifi_station_get_config_default(&saved)) return;
  // The chip keeps both without an end mark when they are of full length.
  memcpy(g_saved.name, saved.ssid, sizeof(saved.ssid));
  memcpy(g_saved.password, saved.password, sizeof(saved.password));
}

const char* onlineSavedName() { return g_saved.name; }

bool onlineAsk(const String& name, const String& password) {
  if (!name.length() || name.length() >= sizeof(g_home.name) ||
      password.length() >= sizeof(g_home.password))
    return false;
  if (!password.length() && name == g_saved.name) {
    g_home = g_saved;
  } else {
    strcpy(g_home.name, name.c_str());
    strcpy(g_home.password, password.c_str());
  }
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

void onlineRun() {
  g_asked = false;
  installClear();
  if (!joinHome()) return installFail("wifi");
  if (!waitForTime()) return installFail("time");
  installRelease();
  if (!installDone()) return;
  screenDone();
  delay(500);
  ESP.restart();
}

}  // namespace loader
