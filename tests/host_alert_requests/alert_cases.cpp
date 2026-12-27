// Host test of the requests to the two alert servers: the check of Kyiv
// (Kyiv Digital), the check of a region, the target list and the request of
// the alert map (all three NEPTUN).
// tests/test_alert_requests.py cuts the real functions out of
// src/MiniClient.cpp into alert_code.inc and builds them together with the
// stand-ins below. They note the certificate list of each request and give
// the next answer.
#define USP_MINI_TARGETS 1
#define USP_MINI_ALERT_MAP 1
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <string>

#include <ArduinoJson.h>

#include "MiniData.h"
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniRegionalTargets.h"
#include "TlsGate.h"
#define private public   // the test starts single requests
#include "MiniClient.h"
#undef private

const TlsGateStats& tlsGateStats() {
  static const TlsGateStats none;
  return none;
}

namespace uspmini {
namespace {

// Stand-ins for the certificate lists: only the choice is looked at here.
const char kAlertRoots[] = "full list";
const char kAlertGoogleRoots[] = "short list";

const char kAlertUrl[] = "kyiv";
const char kRegionalUrl[] = "region";
const char kTargetsUrl[] = "targets";
constexpr size_t kRegionalMax = 65535;
constexpr uint16_t kTargetsRx = 4096;
constexpr uint32_t kTargetsPollMs = 90000, kUnplacedWaitMs = 60000;
constexpr uint32_t kTargetsRetryMs = 180000, kTargetsConnectMs = 3000;
constexpr uint32_t kTargetsHttpMs = 4000;

struct Session {
  void clear() {}
} alertSession, mapSession;

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  const char* trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  bool alertPoll = false;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};
AlertMap* listLevels = nullptr;   // where the request puts the levels it reads
template<template<class> class Parser, class Out> struct ParserSink {
  ParserSink(RegionalChoice choice, Out&, size_t, const char*) { listLevels = choice.map; }
};

// What the next request gives: HTTP code, TLS error, reason ("" is good).
struct Answer {
  int status;
  int tls;
  const char* error;
};
const Answer kGood{200, 0, ""};
const Answer kUntrusted{-1, kWeatherUntrustedChain, "TLS chain"};
const Answer kNoMemory{0, 0, "TLS heap after trust"};
const Answer kLost{-1, 0, "HTTP transport"};

Answer answer;
std::string usedTrust;   // the certificate list of the last request
bool usedPoll = false;   // the last request may start with less memory
waitingclients::Room askedRoom;   // what the last check asked the web page for
void webPortalMakeRoom(const waitingclients::Room& need) { askedRoom = need; }
uint16_t redRegion = 0;  // the list has this region in red (0: none)

// As in the firmware, a request refused before it starts sets only the
// HTTP code to 0 and leaves the TLS error of the request before.
template<class Sink> bool fetchBody(const FetchRequest& rq, Sink&, const FetchReport& out) {
  usedTrust = rq.trust;
  usedPoll = rq.alertPoll;
  // Also for an answer that breaks off: its first records were read.
  if (listLevels && redRegion && answer.status == 200) listLevels->note(redRegion, 2, false);
  out.diag.status = answer.status;
  if (answer.status) out.diag.tls = answer.tls;
  out.error = answer.error;
  out.tooLarge = false;
  return !*answer.error;
}
bool fetch(const FetchRequest& rq, JsonDocument& doc, const FetchReport& out) {
  return fetchBody(rq, doc, out);
}
}  // namespace

// Not looked at here: the age of the target list.
bool MiniClient::targetsUsable() const { return true; }

#include "alert_code.inc"

namespace {
const std::string kShort = kAlertGoogleRoots;
const std::string kFull = kAlertRoots;
constexpr uint16_t kKyiv = 31, kRegion = 22;

// One alert check of the chosen place with the given answer. Returns the
// certificate list that the request used.
std::string check(MiniClient& client, const Answer& next) {
  answer = next;
  if (client.regionalMode()) client.serviceRegionalAlert();
  else client.serviceKyivAlert();
  return usedTrust;
}
std::string targets(MiniClient& client, const Answer& next) {
  answer = next;
  client.serviceTargets();
  return usedTrust;
}

// One failed check at most, then the full list for good.
void testFullListStays(uint16_t place) {
  MiniClient client;
  client.setAlertRegion(place);
  for (const Answer& next : {kGood, kNoMemory, kLost, kUntrusted})
    assert(check(client, next) == kShort);
  for (const Answer& next : {kNoMemory, kNoMemory, kGood, kLost, kGood})
    assert(check(client, next) == kFull);
}

// Neither list can check the chain: they take turns.
void testNothingTrusted() {
  MiniClient client;
  for (int round = 0; round < 3; ++round) {
    assert(check(client, kUntrusted) == kShort);
    assert(check(client, kUntrusted) == kFull);
  }
}

// Only the alert check itself may start with less free memory. The target
// list and the map use the same certificates, but they wait (issue #307).
void testOnlyTheCheckGoesFirst() {
  MiniClient client;
  assert(check(client, kGood) == kShort && usedPoll);
  client.setAlertRegion(kRegion);
  assert(check(client, kGood) == kShort && usedPoll);
  assert(targets(client, kGood) == kShort && !usedPoll);
  client.serviceAlertMap();
  assert(usedTrust == kShort && !usedPoll);
}

// Each server keeps its own choice through changes of the region.
void testServersAreIndependent() {
  MiniClient client;
  assert(check(client, kUntrusted) == kShort);
  client.setAlertRegion(kRegion);
  assert(check(client, kUntrusted) == kShort);
  assert(check(client, kGood) == kFull);
  client.setAlertRegion(kKyiv);
  assert(check(client, kUntrusted) == kFull);
  assert(check(client, kGood) == kShort);
  client.setAlertRegion(kRegion);
  assert(check(client, kGood) == kFull);
}

// Only the target list meets the other chain: its next request has the
// full list, without a failed alert check.
void testTargetsRecoverAlone() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  assert(check(client, kGood) == kShort);
  assert(targets(client, kUntrusted) == kShort);
  assert(check(client, kNoMemory) == kFull);
  assert(check(client, kGood) == kFull);
  assert(targets(client, kGood) == kFull);
}

// The connections of the web page are closed only when memory has already
// refused the check before, and only as far as the next one needs it. The
// figures are the limits of admitTls() (tests/host_tls_room/room_cases.cpp).
void testRoomOnlyAfterRefusal(uint16_t place) {
  MiniClient client;
  client.setAlertRegion(place);
  const auto asksFor = [&client](const Answer& next, uint32_t free, uint32_t block) {
    answer = next;
    client.serviceAlertCheck(0);
    return askedRoom.free == free && askedRoom.block == block;
  };
  constexpr uint32_t kShortNeed = 27092, kFullNeed = 29012, kBlockNeed = 6400;
  assert(asksFor(kGood, 0, 0) && asksFor(kLost, 0, 0) && asksFor(kNoMemory, 0, 0));
  assert(asksFor(kNoMemory, kShortNeed, kBlockNeed));   // refused again
  assert(asksFor(kGood, kShortNeed, kBlockNeed));
  assert(asksFor(kUntrusted, 0, 0));    // the full list from here on
  assert(asksFor(kNoMemory, 0, 0));
  assert(asksFor(kGood, kFullNeed, kBlockNeed));
  assert(asksFor(kGood, 0, 0));
}

// A map request that fails or breaks off leaves the last good map and
// everything about the owner's alert as they were; the next good one counts.
void testFailedMapChangesNothing() {
  constexpr uint16_t kFirst = 12, kSecond = 20;
  MiniClient client;
  client.setAlertMap(true);
  answer = kGood;
  redRegion = kFirst;
  client.serviceAlertMap();
  assert(client.alertMap() && client.alertMap()->whole(mapArea(kFirst)) == 2);
  const uint32_t shown = client.alertMapRevision();
  const uint32_t checkedAt = client.alertAt_, nextCheck = client.alertDelay_;
  const std::string alertError = client.alertError_;

  redRegion = kSecond;
  const Answer kBrokenOff{200, 0, "regional body incomplete or invalid"};
  const Answer kTimeOver{-1, 0, "request deadline"};
  for (const Answer& next : {kBrokenOff, kTimeOver, kLost, kNoMemory}) {
    answer = next;
    client.serviceAlertMap();
    assert(client.alertMapRevision() == shown);
    assert(client.alertMap()->whole(mapArea(kFirst)) == 2);
    assert(client.alertMap()->whole(mapArea(kSecond)) == 0);
    assert(client.alertAt_ == checkedAt && client.alertDelay_ == nextCheck);
    assert(client.alertError_ == alertError);
  }
  answer = kGood;
  client.mapStore_.clear();   // the stand-in gives no versions: start afresh
  client.serviceAlertMap();
  assert(client.alertMap()->whole(mapArea(kSecond)) == 2);
  redRegion = 0;
}

// Energy saving (MiniSaving.h) never changes when the alerts, the targets
// and the map are asked again: two panels get the same answers, and only
// one of them saves.
void testSavingKeepsAlertPauses(uint16_t place) {
  MiniClient usual, saving;
  saving.setSaving(true);
  for (MiniClient* client : {&usual, &saving}) client->setAlertRegion(place);
  const Answer kRefused{429, 0, "HTTP status"};
  for (const Answer& next : {kGood, kNoMemory, kLost, kLost, kGood, kRefused, kUntrusted, kGood}) {
    for (MiniClient* client : {&usual, &saving}) {
      check(*client, next);
      targets(*client, next);
      client->serviceAlertMap();
    }
    assert(saving.alertDelay_ == usual.alertDelay_);
    assert(saving.targetsDelay_ == usual.targetsDelay_);
    assert(saving.mapDelay_ == usual.mapDelay_);
  }
}
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testFullListStays(kKyiv);
  testFullListStays(kRegion);
  testNothingTrusted();
  testServersAreIndependent();
  testOnlyTheCheckGoesFirst();
  testTargetsRecoverAlone();
  testRoomOnlyAfterRefusal(kKyiv);
  testRoomOnlyAfterRefusal(kRegion);
  testFailedMapChangesNothing();
  testSavingKeepsAlertPauses(kKyiv);
  testSavingKeepsAlertPauses(kRegion);
  std::puts("PASS: alert requests: certificate lists, a failed map request changes nothing, "
            "energy saving keeps the pauses, web requests give way only after a refusal");
}
