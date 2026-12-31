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

// The panel got its first address at `now`.
WifiDrops online(uint32_t now) {
  WifiDrops drops;
  drops.accepted(now);
  drops.gotAddress(now);
  return drops;
}

// Failed joins before the first address, a new join while connected and a
// renewed address are no losses.
void testNoLoss() {
  WifiDrops drops;
  drops.disconnected(1000, 201);
  drops.joining(false);
  drops.accepted(4000);
  drops.gotAddress(5000);
  drops.gotAddress(60000);
  drops.joining(false);
  assert(drops.count() == 0 && drops.kept() == 0);
  assert(statusOf(drops, 60, 60000).empty());
}

// The signal is lost (200), the network is not found twice (201), the panel
// starts two joins, the router accepts it and gives an address 1.5 s later.
void testOneLoss() {
  WifiDrops drops = online(9000);
  drops.disconnected(10000, 200);
  drops.disconnected(13000, 201);
  drops.joining(false);
  drops.disconnected(16000, 201);
  drops.joining(true);
  drops.accepted(83500);
  assert(drops.count() == 0);   // not over yet
  drops.gotAddress(85000);
  assert(drops.count() == 1 && drops.longestMs() == 75000);
  assert(statusOf(drops, 100, 100000) ==
         ",\"miniWifiDrops\":{\"count\":1,\"longestMs\":75000,\"last\":[{\"at\":10,\"ms\":75000,"
         "\"addressMs\":1500,\"reason\":200,\"lastReason\":201,\"fails\":3,\"joins\":2,"
         "\"moves\":1}]}");
}

// Between two joins the core and the panel disconnect by themselves (8 and
// 36). The count and the last reason are those of the real failures. When
// the panel itself ends a good connection, that is the reason of the loss.
void testOwnDisconnects() {
  WifiDrops drops = online(0);
  drops.disconnected(1000, 200);
  drops.disconnected(1100, 36);
  drops.disconnected(4000, 201);
  drops.disconnected(4100, 36);
  drops.accepted(5000);
  drops.disconnected(5500, 8);
  drops.gotAddress(9000);
  assert(drops.at(0).reason == 200 && drops.at(0).lastReason == 201 && drops.at(0).fails == 2);
  assert(drops.at(0).addressMs == 0);   // the panel left the router again
  drops.disconnected(20000, 8);
  drops.disconnected(20100, 36);
  drops.gotAddress(21000);
  assert(drops.at(1).reason == 8 && drops.at(1).lastReason == 8 && drops.at(1).fails == 1);
}

// The main loop was busy the whole time and saw the panel connected before
// and after. The loss still counts, with the first and the last reason.
void testLossDuringDownload() {
  WifiDrops drops = online(0);
  drops.disconnected(1000, 200);
  drops.disconnected(1400, 2);
  drops.disconnected(1900, 201);
  drops.accepted(2500);
  drops.gotAddress(3000);
  assert(drops.count() == 1);
  const auto& drop = drops.at(0);
  assert(drop.at == 1000 && drop.ms == 2000 && drop.addressMs == 500);
  assert(drop.reason == 200 && drop.lastReason == 201 && drop.fails == 3 && drop.joins == 0);
}

// The router keeps the panel, only the address is lost: no disconnect, so
// no reason. A late "address lost" inside a loss does not start it again.
void testAddressLost() {
  WifiDrops drops = online(1000);
  drops.addressLost(2000);
  drops.gotAddress(32000);
  assert(drops.at(0).ms == 30000 && drops.at(0).addressMs == 30000);
  assert(drops.at(0).reason == 0 && drops.at(0).lastReason == 0 && drops.at(0).fails == 0);
  drops.disconnected(40000, 8);
  drops.accepted(159000);
  drops.addressLost(160000);
  drops.gotAddress(161000);
  assert(drops.count() == 2 && drops.at(1).ms == 121000 && drops.at(1).addressMs == 2000);
  // The panel then leaves by itself to join again: still no reason.
  for (uint16_t own : {8, 36}) {
    drops.addressLost(200000);
    drops.joining(false);
    drops.disconnected(200100, own);
    drops.accepted(203000);
    drops.gotAddress(203600);
    const auto& last = drops.at(uint8_t(drops.kept() - 1));
    assert(last.reason == 0 && last.lastReason == 0 && last.fails == 0);
    assert(last.joins == 1 && last.addressMs == 600);
  }
}

// Accepted, refused and accepted again: only the last wait for an address
// counts.
void testAcceptedTwice() {
  WifiDrops drops = online(0);
  drops.addressLost(1000);
  drops.disconnected(5000, 15);
  drops.accepted(8000);
  drops.gotAddress(9000);
  assert(drops.at(0).ms == 8000 && drops.at(0).addressMs == 1000);
  assert(drops.at(0).reason == 15 && drops.at(0).fails == 1);
}

// All losses are counted, the last four are kept, also when millis() starts
// again from 0 in the middle of one.
void testManyLosses(uint32_t start) {
  WifiDrops drops = online(start);
  for (uint32_t i = 0; i < 6; ++i) {
    const uint32_t at = start + i * 10000;
    drops.disconnected(at + 1000, uint16_t(i + 1));
    drops.gotAddress(at + 2000 + i);
  }
  assert(drops.count() == 6 && drops.kept() == 4 && drops.longestMs() == 1005);
  for (uint8_t i = 0; i < 4; ++i) {
    assert(drops.at(i).reason == i + 3 && drops.at(i).ms == 1002u + i);
    assert(drops.at(i).fails == 1 && drops.at(i).joins == 0);
  }
}
}  // namespace

// The event history sees the loss that goes on and the last one that is over.
// The Ultra keeps only that one.
void testLossesForHistory() {
  uspmini::WifiDropsOf<1> drops;
  drops.gotAddress(1000);
  assert(!drops.losses().down && drops.losses().ended == 0);
  drops.disconnected(5000, 200);
  drops.disconnected(8000, 201);
  auto seen = drops.losses();
  assert(seen.down && seen.downAt == 5000 && seen.downReason == 200 && seen.ended == 0);
  drops.gotAddress(47000);
  drops.disconnected(60000, 8);
  seen = drops.losses();
  assert(seen.ended == 1 && seen.at == 5000 && seen.ms == 42000 && seen.reason == 200);
  assert(seen.down && seen.downAt == 60000 && seen.downReason == 8);
  drops.gotAddress(63000);
  seen = drops.losses();
  assert(!seen.down && seen.ended == 2 && seen.at == 60000 && seen.ms == 3000 && seen.reason == 8);
}

int main() {
  testNoLoss();
  testOneLoss();
  testOwnDisconnects();
  testLossDuringDownload();
  testAddressLost();
  testAcceptedTwice();
  testLossesForHistory();
  for (uint32_t start : {0u, UINT32_MAX - 41500}) testManyLosses(start);
  std::puts("wifi drops: ok");
}
