// Fuel prices in the status reply, for the generator cost calculator of the
// settings page (src/MiniFuelStatus.h).
// Build: g++ -std=c++17 -I src -I tests/host_include -I <ArduinoJson folder>
//        tests/test_fuel_status.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniFuelStatus.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Collects everything the writer sends, as the web client would get it.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};

// The clock of the checks: one hour after the file was made.
constexpr uint32_t kFileAt = 1797260000;
constexpr int64_t kNow = int64_t(kFileAt) + 3600;

// Write the prices the way handleStatus does, inside an object of its own,
// and read the reply back. Small pieces (17 bytes) check that a value cut
// between two pieces still arrives whole.
static JsonDocument reply(const FuelPrices& prices, int64_t now, std::string* text = nullptr) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::jsonout::raw(out, "{\"fw\":\"USP Mini\"");
  writeFuelPrices(out, prices, now);
  smalltv::jsonout::raw(out, "}");
  out.flush();
  if (text) *text = sink.body;
  JsonDocument doc;
  if (deserializeJson(doc, sink.body)) doc.clear();
  return doc;
}

// WOG with all three prices, KLO without gas: both read now.
static FuelPrices sample() {
  FuelPrices prices;
  prices.at = kFileAt;
  prices.chainAt[0] = kFileAt;
  prices.price[0][0] = 8190;
  prices.price[0][1] = 9490;
  prices.price[0][2] = 5990;
  prices.chainAt[2] = kFileAt;
  prices.price[2][0] = 7970;
  prices.price[2][1] = 9170;
  return prices;
}

static void testFresh() {
  std::string text;
  const JsonDocument doc = reply(sample(), kNow, &text);
  const auto all = doc["miniFuelPrices"];
  check("the reply is valid JSON with the prices", all.is<JsonObjectConst>());
  check("two chains are sent", all.size() == 2);
  check("WOG has its three prices in kopecks",
        all["wog"]["a95"] == 8190 && all["wog"]["dp"] == 9490 && all["wog"]["lpg"] == 5990);
  check("fresh prices are not old", all["wog"]["old"] == false && all["klo"]["old"] == false);
  check("a fuel without a price is left out, not sent as 0",
        all["klo"]["a95"] == 7970 && all["klo"]["lpg"].isNull());
  check("a chain the file does not have is not sent", all["okko"].isNull());
  check("the text is compact",
        text == "{\"fw\":\"USP Mini\",\"miniFuelPrices\":{\"wog\":{\"old\":false,\"a95\":8190,"
                "\"dp\":9490,\"lpg\":5990},\"klo\":{\"old\":false,\"a95\":7970,\"dp\":9170}}}");
}

static void testAge() {
  FuelPrices prices = sample();
  // KLO was last read two days ago: old, but still sent.
  prices.chainAt[2] = kFileAt - 2 * 86400;
  JsonDocument doc = reply(prices, kNow);
  check("a chain older than 36 hours is marked old",
        doc["miniFuelPrices"]["klo"]["old"] == true &&
        doc["miniFuelPrices"]["wog"]["old"] == false);
  // Eight days later everything is older than a week: still sent, as old.
  doc = reply(sample(), int64_t(kFileAt) + 8 * 86400);
  check("prices older than a week are still sent and marked old",
        doc["miniFuelPrices"].size() == 2 &&
        doc["miniFuelPrices"]["wog"]["old"] == true);
}

static void testLargest() {
  // Every chain with every price at its largest: the longest reply.
  FuelPrices prices;
  prices.at = kFileAt;
  for (int chain = 0; chain < kFuelChains; chain++) {
    prices.chainAt[chain] = kFileAt;
    for (int kind = 0; kind < kFuelKinds; kind++) prices.price[chain][kind] = kFuelMaxKopecks;
  }
  std::string text;
  const JsonDocument doc = reply(prices, kNow, &text);
  check("all six chains are sent", doc["miniFuelPrices"].size() == 6);
  // The limit written in MiniFuelStatus.h: at most 400 bytes in all.
  check("the longest reply stays under 400 bytes",
        text.size() - std::string("{\"fw\":\"USP Mini\"}").size() <= 400);
}

// The average of Ukraine is not a chain: it is never sent with the
// chains, even when the panel has it.
#if USP_MINI_FUEL_AVERAGE
static void testAverageLeftOut() {
  FuelPrices prices = sample();
  prices.chainAt[kFuelAverage] = kFileAt;
  prices.price[kFuelAverage][0] = 8165;
  const JsonDocument doc = reply(prices, kNow);
  check("the average is not sent as a chain",
        doc["miniFuelPrices"].size() == 2 && !doc["miniFuelPrices"]["ua"].is<JsonObjectConst>());
}

static JsonDocument averageReply(const FuelAverageReceipt& r, int64_t now,
                                 bool clockReady = true, size_t* size = nullptr) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::jsonout::raw(out, "{\"fw\":\"USP Mini\"");
  writeFuelAverageReceipt(out, r, now, clockReady);
  smalltv::jsonout::raw(out, "}");
  out.flush();
  if (size) *size = sink.body.size();
  JsonDocument doc;
  if (deserializeJson(doc, sink.body)) doc.clear();
  return doc;
}

static void testAverageReceipt() {
  size_t size = 0;
  FuelAverageReceipt r{true, true, true, 200, kFileAt, kFileAt - 3600};
  JsonDocument doc = averageReply(r, kNow, true, &size);
  auto a = doc["miniFuelAverageReceipt"];
  check("separate average receipt is valid JSON",
        a.is<JsonObjectConst>() && a.size() == 7);
  check("successful response distinguished from capability",
        a["selected"] == true && a["tried"] == true &&
        a["http"] == 200 && a["lastOk"] == true);
  check("publication and data times are independent",
        a["fileTime"] == kFileAt && a["dataTime"] == kFileAt - 3600);
  check("actual data age", a["age"] == "fresh");
  check("receipt adds <= 160 bytes", size - std::string("{\"fw\":\"USP Mini\"}").size() <= 160);

  r.lastOk = false;
  r.http = 404;
  doc = averageReply(r, kNow);
  check("cached good data is retained after HTTP 404",
        doc["miniFuelAverageReceipt"]["http"] == 404 &&
        doc["miniFuelAverageReceipt"]["lastOk"] == false &&
        doc["miniFuelAverageReceipt"]["age"] == "fresh");
  r.http = -1;
  doc = averageReply(r, int64_t(r.dataAt) + kFuelFreshSec);
  check("signed transport error and stale boundary",
        doc["miniFuelAverageReceipt"]["http"] == -1 &&
        doc["miniFuelAverageReceipt"]["age"] == "stale");
  doc = averageReply(r, int64_t(r.dataAt) + kFuelKeepSec);
  check("a week old average is still stale, never expired",
        doc["miniFuelAverageReceipt"]["age"] == "stale");
  doc = averageReply(r, kNow, false);
  check("unsynced clock never claims fresh",
        doc["miniFuelAverageReceipt"]["age"] == "unknown");
  doc = averageReply({true, false, false, 0, 0, 0}, kNow);
  check("selected before first request",
        doc["miniFuelAverageReceipt"]["age"] == "missing" &&
        doc["miniFuelAverageReceipt"]["tried"] == false);
  doc = averageReply({false, false, false, 0, 0, 0}, kNow);
  check("feature present but row disabled",
        doc["miniFuelAverageReceipt"]["age"] == "disabled");
  doc = averageReply({true, true, false, 200, 0, 0}, kNow);
  check("HTTP 200 with invalid contents not counted as success",
        doc["miniFuelAverageReceipt"]["http"] == 200 &&
        doc["miniFuelAverageReceipt"]["lastOk"] == false &&
        doc["miniFuelAverageReceipt"]["age"] == "missing");
}
#endif

int main() {
  testFresh();
  testAge();
  testLargest();
#if USP_MINI_FUEL_AVERAGE
  testAverageLeftOut();
  testAverageReceipt();
#endif
  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
