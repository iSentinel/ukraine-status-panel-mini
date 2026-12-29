// Host test of src/WifiDrops.h: how the ESP32 boards record the losses of
// the home Wi-Fi, and how /api/status shows them.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

static size_t hostStrlcpy(char* dst, const char* src, size_t cap) {
  const size_t len = std::strlen(src);
  if (cap) {
    const size_t n = len < cap - 1 ? len : cap - 1;
    std::memcpy(dst, src, n);
    dst[n] = 0;
  }
  return len;
}
#define strlcpy hostStrlcpy
#include "StatusJson.h"
#undef strlcpy
#include "WifiDrops.h"

using uspmini::WifiDrops;
using uspmini::WifiSeen;

namespace {
// Collects what the status writer sends.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};
std::string statusOf(const WifiDrops& drops, uint32_t uptime, uint32_t now) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::writeWifiDrops(out, drops, uptime, now);
  out.flush();
  return sink.body;
}

// A panel that stays connected has nothing to show.
void testNoLoss() {
  WifiDrops drops;
  for (uint32_t now = 0; now < 60000; now += 100) drops.step(now, {true, true, 201, 7});
  assert(drops.count() == 0 && drops.kept() == 0);
  assert(statusOf(drops, 60, 60000).empty());
}

// The signal is lost (200), the network is not found twice (201), the panel
// starts two joins, the router accepts it and gives an address 1.5 s later.
void testOneLoss() {
  WifiDrops drops;
  drops.step(9000, {true, true, 8, 3});   // code and count from before
  drops.step(10000, {false, false, 200, 4});
  drops.step(13000, {false, false, 201, 5});
  drops.joining(false);
  drops.step(16000, {false, false, 201, 6});
  drops.joining(true);
  drops.step(83500, {false, true, 201, 6});
  drops.step(85000, {true, true, 201, 6});
  assert(drops.count() == 1 && drops.longestMs() == 75000);
  assert(statusOf(drops, 100, 100000) ==
         ",\"miniWifiDrops\":{\"count\":1,\"longestMs\":75000,\"last\":[{\"at\":10,\"ms\":75000,"
         "\"addressMs\":1500,\"reason\":200,\"lastReason\":201,\"fails\":3,\"joins\":2,"
         "\"moves\":1}]}");
}

// The router keeps the panel, only the address is lost: there is no
// disconnect, so the code of an older one must not show up.
void testAddressLost() {
  WifiDrops drops;
  drops.step(1000, {true, true, 201, 2});
  drops.step(2000, {false, true, 201, 2});
  drops.step(32000, {true, true, 201, 2});
  const auto& drop = drops.at(0);
  assert(drop.ms == 30000 && drop.addressMs == 30000);
  assert(drop.reason == 0 && drop.lastReason == 0 && drop.fails == 0);
}

// A refused try in between: only the last wait for an address counts.
void testAcceptedTwice() {
  WifiDrops drops;
  drops.step(0, {true, true, 0, 0});
  drops.step(1000, {false, true, 0, 0});
  drops.step(5000, {false, false, 15, 1});
  drops.step(8000, {false, true, 15, 1});
  drops.step(9000, {true, true, 15, 1});
  assert(drops.at(0).ms == 8000 && drops.at(0).addressMs == 1000);
}

// All losses are counted, the last four are kept, also when millis() starts
// again from 0 in the middle of one.
void testManyLosses(uint32_t start) {
  WifiDrops drops;
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t at = start + i * 10000;
    drops.step(at, {true, true, uint16_t(i), i});
    drops.step(at + 1000, {false, false, uint16_t(i + 1), i + 1});
    drops.step(at + 2000 + i, {true, true, uint16_t(i + 1), i + 1});
  }
  assert(drops.count() == 6 && drops.kept() == 4 && drops.longestMs() == 1005);
  for (uint8_t i = 0; i < 4; ++i) {
    assert(drops.at(i).reason == i + 3 && drops.at(i).ms == 1002u + i);
    assert(drops.at(i).fails == 1 && drops.at(i).joins == 0);
  }
}
}  // namespace

int main() {
  testNoLoss();
  testOneLoss();
  testAddressLost();
  testAcceptedTwice();
  for (uint32_t start : {0u, UINT32_MAX - 41500}) testManyLosses(start);
  std::puts("wifi drops: ok");
}
