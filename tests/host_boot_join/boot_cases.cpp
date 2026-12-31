// Which saved networks the real netBegin() of src/Net.cpp tries at the start
// and for how long (issue 476). test_boot_join.py cuts the code out of the
// source; the radio, the clock and the settings are stand-ins.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "MiniWifiRetryPolicy.h"
#include "WifiLog.h"

#define F(text) text
#define USP_WIFI_LOG 1
#define FW_HOST_MODEL "test"
#define USP_SNPRINTF std::snprintf
constexpr uint8_t MAX_WIFI_NETS = 4;

namespace {
struct WifiCred { std::string ssid, pass; };
struct Settings {
  WifiCred wifi[MAX_WIFI_NETS];
  uint8_t wifiCount = 0;
  bool integrityFailed = false;
  std::string hostname;
};
struct Heard { std::string ssid; int rssi; };
struct Attempt { uint8_t index; uint32_t ms; };

uint32_t clockMs = 0;
uint32_t millis() { return clockMs; }
void delay(uint32_t ms) { clockMs += ms; }
void yield() {}

std::vector<Attempt> attempts;
int joinable = -1;           // the saved network that lets the panel in
uint32_t joinTakesMs = 0;    // and how long that takes
uint32_t hotspotAt = 0;      // when the setup hotspot opened, 0: not at all

enum { WIFI_STA, NET_STA };
struct Address { std::string toString() const { return "address"; } };
struct Radio {
  int result = 0;            // of the search; below 0: it failed
  std::vector<Heard> heard;
  int scanNetworks() { return result; }
  std::string SSID(int i) const { return heard[i].ssid; }
  int32_t RSSI(int i) const { return heard[i].rssi; }
  int channel(int) const { return 6; }
  void scanDelete() {}
  void persistent(bool) {}
  void setAutoReconnect(bool) {}
  void mode(int) {}
  void disconnect() {}
  Address localIP() const { return {}; }
} WiFi;
struct { bool begin(const char*) { return false; } void addService(const char*, const char*, int) {} } MDNS;
struct { void println(const char*) {} } Serial;

const Settings* g_cfg = nullptr;
char g_hostname[33] = "";
const char* g_failText = "";
int8_t g_curNet = -1;
int g_mode = 0;
uint8_t g_longJoin = 0;
bool g_assoc = false;

void logEvent(uint8_t, uint8_t) {}
void logBoot() {}
void netHookEvents() {}
void netDisable() {}
bool platformReadStationMac(uint8_t*) { return true; }
bool platformSetHostname(const char*) { return true; }
void recordFailure(const std::string&) { attempts.back().ms = clockMs - attempts.back().ms; }
void beginJoin(const WifiCred& n) {
  uint8_t index = 0;
  while (g_cfg->wifi[index].ssid != n.ssid) ++index;
  attempts.push_back({index, clockMs});   // the start, until it fails
}
bool stationReady() {
  const Attempt& now = attempts.back();
  return now.index == joinable && clockMs - now.ms >= joinTakesMs;
}
void startAP(const Settings&) { hotspotAt = clockMs; }
}  // namespace
namespace uspmini {
bool resolveHostname(const char*, const char*, const uint8_t*, char (&)[33]) { return true; }
}  // namespace uspmini

namespace {
#include "boot_code.inc"

// Starts the panel with networks "a", "b", ... after a search with `result`.
void start(uint8_t count, int result, std::vector<Heard> heard = {}) {
  Settings s;
  s.wifiCount = count;
  for (uint8_t i = 0; i < count; ++i) s.wifi[i].ssid = std::string(1, char('a' + i));
  WiFi.result = result;
  WiFi.heard = heard;
  attempts.clear();
  clockMs = hotspotAt = 0;
  netBegin(s, nullptr);
}

// The networks were tried in this order, each for about this time.
void expect(const std::vector<Attempt>& want) {
  assert(attempts.size() == want.size());
  for (size_t i = 0; i < want.size(); ++i) {
    assert(attempts[i].index == want[i].index);
    assert(attempts[i].ms >= want[i].ms && attempts[i].ms <= want[i].ms + 200);
  }
}

// The search failed: nobody knows which networks are there.
void testFailedSearch() {
  for (int result : {-1, -2}) {
    start(4, result);
    expect({{0, 30000}, {1, 8000}, {2, 8000}, {3, 8000}});
    assert(hotspotAt && hotspotAt < 60000);
    assert(g_longJoin == 1);   // the same limits later in setup mode
  }
  // A slow router lets the panel in only after 20 seconds.
  joinable = 0;
  joinTakesMs = 20000;
  start(2, -2);
  assert(!hotspotAt && g_curNet == 0 && attempts.size() == 1);
  joinable = -1;
}

// The search worked and heard nothing, or no saved network.
void testNothingFound() {
  start(3, 0);
  expect({{0, 8000}, {1, 8000}, {2, 8000}});
  assert(g_longJoin == 0);
  start(2, 1, {{"other", -40}});
  expect({{0, 8000}, {1, 8000}});
}

// Networks that were heard come first, the strongest one before the others.
void testFound() {
  start(3, 3, {{"b", -70}, {"other", -30}, {"c", -50}});
  expect({{2, 30000}, {1, 30000}, {0, 8000}});
  assert(g_longJoin == 6);
}

// A single network always gets the long time.
void testOneNetwork() {
  for (int result : {-2, -1, 0}) {
    start(1, result);
    expect({{0, 30000}});
    assert(g_longJoin == 1);
  }
}
}  // namespace

int main() {
  testFailedSearch();
  testNothingFound();
  testFound();
  testOneNetwork();
  std::puts("PASS: the saved networks at the start, after a good and a failed search");
}
