// Host test of the requests to the two alert servers: the check of Kyiv
// (Kyiv Digital), the check of a region (NEPTUN, and siren.pp.ua when that
// fails), the target list and the request of the alert map (both NEPTUN).
// tests/test_alert_requests.py cuts the real functions out of
// src/MiniClient.cpp into alert_code.inc and builds them together with the
// stand-ins below. They note the certificate list of each request and give
// the next answer.
#define USP_MINI_TARGETS 1
#define USP_MINI_ALERT_MAP 1
#define USP_MINI_ALERT_RELAY 1
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <string>

#include <ArduinoJson.h>

#include "MiniData.h"
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniRegionalTargets.h"
#include "MiniSirenAlerts.h"
#include "TlsGate.h"
#define private public   // the test starts single requests
#include "MiniClient.h"
#undef private

const TlsGateStats& tlsGateStats() {
  static const TlsGateStats none;
  return none;
}

// The Wi-Fi and the clock always work here.
bool netConnected() { return true; }
bool clockSynced() { return true; }

namespace uspmini {
namespace {

// Stand-ins for the certificate lists: only the choice is looked at here.
const char kAlertRoots[] = "full list";
const char kAlertGoogleRoots[] = "short list";
const char kWeatherRoots[] = "full list";
const char kWeatherX1[] = "short list";

const char kAlertUrl[] = "kyiv";
const char kRegionalUrl[] = "region";
const char kSirenUrl[] = "siren";
const char kTargetsUrl[] = "targets";
constexpr size_t kRegionalMax = 65535, kSirenMax = 98304;
constexpr uint32_t kSirenMaxAgeSec = 60;
constexpr int HTTP_CODE_NOT_MODIFIED = 304;
constexpr uint16_t kTargetsRx = 4096;
constexpr uint32_t kTargetsPollMs = 90000, kUnplacedWaitMs = 60000;
constexpr uint32_t kTargetsRetryMs = 180000, kTargetsConnectMs = 3000;
constexpr uint32_t kTargetsHttpMs = 4000;

struct SessionCache {
  void clear() {}
} alertSession, neptunSession;
LinkWatch g_linkWatch;   // the record of the real one (tests/test_link_watch.cpp)

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  const char* trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  bool alertPoll = false;
  uint32_t maxAgeSec = 15;
  char* tag = nullptr;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};
bool ownAlert = false;            // the list has a red alert of the chosen region
void fillFrame(RegionalFrame& frame) {
  if (!ownAlert) return;
  frame.evidence = RegionalEvidence::Active;
  frame.entries = frame.matched = 1;
}
void fillFrame(RegionalTargets&) {}
AlertMap* listLevels = nullptr;   // where the request puts the levels it reads
AreaKinds* listKinds = nullptr;   // the same for the kinds of targets
template<template<class> class Parser, class Out> struct ParserSink {
  ParserSink(RegionalChoice choice, Out& out, size_t, const char*) {
    listLevels = choice.map;
    listKinds = choice.kinds;
    fillFrame(out);
  }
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
std::string usedUrl;     // the address of the last request
std::string sentTag;     // the mark of the list that it named
std::string usedTrust;   // the certificate list of the last request
bool usedPoll = false;   // the last request may start with less memory
waitingclients::Room askedRoom;   // what the last check asked the web page for
void webPortalMakeRoom(const waitingclients::Room& need) { askedRoom = need; }
bool pageBusy = false;   // the web page needs the connection now
bool webPortalNeedsNetwork() { return pageBusy; }
enum class Rejoin : uint8_t { NotNow, Refused, Accepted };   // as in Net.h
Rejoin rejoin = Rejoin::Accepted;
unsigned rejoins = 0;    // how often the panel was asked to join again
Rejoin netRejoin() { ++rejoins; return rejoin; }
uint16_t redRegion = 0;  // the list has this region in red (0: none)
uint16_t droneRegion = 0;   // the target list has a drone there (0: none)

// As in the firmware, a request refused before it starts sets only the
// HTTP code to 0 and leaves the TLS error of the request before.
template<class Sink> bool fetchBody(const FetchRequest& rq, Sink&, const FetchReport& out) {
  usedUrl = rq.url;
  sentTag = rq.tag ? rq.tag : "";
  if (rq.tag && answer.status == 200) strcpy(rq.tag, "\"mark\"");
  usedTrust = rq.trust;
  usedPoll = rq.alertPoll;
  // Also for an answer that breaks off: its first records were read.
  if (listLevels && redRegion && answer.status == 200) listLevels->note(redRegion, 2, false);
  if (listKinds && droneRegion && answer.status == 200) listKinds->note(droneRegion, Drone);
  if (rq.alertPoll)
    g_linkWatch.note(LinkWay::Alert, linkAnswer(answer.status, answer.tls, false), millis());
  out.diag.status = answer.status;
  if (answer.status) out.diag.tls = answer.tls;
  out.error = answer.error;
  out.tooLarge = false;
  return !*answer.error;
}
bool fetch(const FetchRequest& rq, JsonDocument& doc, const FetchReport& out) {
  deserializeJson(doc, "{\"current\":{\"state\":0,\"created_at\":\"\",\"causes\":[]}}");
  return fetchBody(rq, doc, out);
}
}  // namespace

// Not looked at here: the age of the target list.
bool MiniClient::targetsUsable() const { return true; }
void MiniClient::yieldSports() {}   // the sports files: test_sports_schedule.py

#include "alert_code.inc"

namespace {
const std::string kShort = kAlertGoogleRoots;
const std::string kFull = kAlertRoots;
constexpr uint16_t kKyiv = 31, kRegion = 22;

// One alert check of the chosen place with the given answer. Returns the
// certificate list that the request used.
std::string check(MiniClient& client, const Answer& next) {
  answer = next;
  client.serviceAlertCheck(millis());
  return usedTrust;
}
std::string targets(MiniClient& client, const Answer& next) {
  answer = next;
  client.serviceTargets();
  return usedTrust;
}

// Choose a place that only NEPTUN is asked about.
void chooseNeptun(MiniClient& client, uint16_t place) {
  client.setAlertRegion(place);
  client.source_.reset(false);
}

// Choose a place while NEPTUN does not answer: siren.pp.ua is asked.
void chooseSiren(MiniClient& client, uint16_t place) {
  client.setAlertRegion(place);
  check(client, kLost);
  assert(client.alertServer() == AlertServer::Siren);
}

// One failed check at most, then the full list for good.
void testFullListStays(uint16_t place) {
  MiniClient client;
  chooseNeptun(client, place);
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
  chooseNeptun(client, kRegion);
  assert(check(client, kGood) == kShort && usedPoll);
  assert(targets(client, kGood) == kShort && !usedPoll);
  client.serviceAlertMap();
  assert(usedTrust == kShort && !usedPoll);
}

// Each server keeps its own choice through changes of the region.
void testServersAreIndependent() {
  MiniClient client;
  assert(check(client, kUntrusted) == kShort);
  chooseNeptun(client, kRegion);
  assert(check(client, kUntrusted) == kShort);
  assert(check(client, kGood) == kFull);
  client.setAlertRegion(kKyiv);
  assert(check(client, kUntrusted) == kFull);
  assert(check(client, kGood) == kShort);
  chooseNeptun(client, kRegion);
  assert(check(client, kGood) == kFull);
}

// Only the target list meets the other chain: its next request has the
// full list, without a failed alert check.
void testTargetsRecoverAlone() {
  MiniClient client;
  chooseNeptun(client, kRegion);
  assert(check(client, kGood) == kShort);
  assert(targets(client, kUntrusted) == kShort);
  assert(check(client, kNoMemory) == kFull);
  assert(check(client, kGood) == kFull);
  assert(targets(client, kGood) == kFull);
}

// Before every check the web page is asked for exactly the memory that this
// check needs. The figures are the limits of admitTls()
// (tests/host_tls_room/room_cases.cpp).
constexpr uint32_t kShortNeed = 27092, kFullNeed = 29012;
void testAsksForItsRoom(uint16_t place) {
  MiniClient client;
  chooseNeptun(client, place);   // for Kyiv nothing changes by that
  const auto asksFor = [&client](const Answer& next, uint32_t free) {
    answer = next;
    client.serviceAlertCheck(millis());
    return askedRoom.free == free && askedRoom.block == 6400;
  };
  assert(asksFor(kGood, kShortNeed) && asksFor(kNoMemory, kShortNeed));
  assert(asksFor(kUntrusted, kShortNeed));   // the full list from here on
  assert(asksFor(kGood, kFullNeed) && asksFor(kGood, kFullNeed));
}

// After two unanswered checks in a row the panel joins the network
// again, not at every next one, and not while the web page needs the
// connection. When it was not the time for a join, the next check asks again (#436).
void testJoinsAgainOnce() {
  MiniClient client;
  g_linkWatch = LinkWatch();
  rejoins = 0;
  const auto lost = [&client] {
    check(client, kLost);
    return rejoins;
  };
  assert(lost() == 0);
  pageBusy = true;
  assert(lost() == 0);
  pageBusy = false;
  rejoin = Rejoin::NotNow;
  assert(lost() == 1 && !g_linkWatch.joins() && !g_linkWatch.refusedJoins());
  rejoin = Rejoin::Refused;
  assert(lost() == 2 && !g_linkWatch.joins() && g_linkWatch.refusedJoins() == 1);
  rejoin = Rejoin::Accepted;
  assert(lost() == 2);   // a check has to be answered first
  check(client, kGood);
  assert(lost() == 2 && lost() == 3 && g_linkWatch.joins() == 1);
}

// A region with two servers: both have to stay silent. NEPTUN alone is not
// enough, also when the checks of the other one were not sent for lack of
// memory or broke off for another reason.
void testBothServersSilent() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  g_linkWatch = LinkWatch();
  rejoins = 0;
  for (const Answer& between : {kNoMemory, kUntrusted}) {
    check(client, kLost);
    assert(usedUrl == kRegionalUrl);
    while (client.source_.server() == AlertServer::Siren) check(client, between);
    check(client, kLost);
    assert(usedUrl == kRegionalUrl && rejoins == 0);
    check(client, kGood);
    client.source_.reset(true);
  }
  check(client, kLost);
  check(client, kLost);
  assert(usedUrl == kSirenUrl && rejoins == 1);
}

// The memory is that of the server which the check goes to, also when this
// check is the one that returns to NEPTUN.
void testRoomFollowsTheServer() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  check(client, kUntrusted);   // NEPTUN needs its full list from here on
  assert(usedUrl == kRegionalUrl && askedRoom.free == kShortNeed);
  check(client, kGood);
  assert(usedUrl == kSirenUrl && askedRoom.free == kShortNeed);
  client.source_.since_ -= AlertSource::kReturnMs;
  client.alertRx_ = 8192;      // for a long record of siren.pp.ua
  check(client, kGood);
  assert(usedUrl == kRegionalUrl && askedRoom.free == kFullNeed && client.alertRx_ == 4096);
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

// The kinds of threats on the map: from a request of the map itself, which
// leaves everything about the own alert alone, or from the target list of
// the own alert. A request that fails or breaks off keeps the last kinds.
void testMapKinds() {
  constexpr uint16_t kFirst = 12, kSecond = 20;
  MiniClient client;
  client.setAlertRegion(kRegion);
  client.setMapKinds(true);
  droneRegion = kFirst;
  answer = kGood;
  const uint32_t checkedAt = client.alertAt_, nextCheck = client.alertDelay_;
  client.serviceMapKinds();
  assert(client.mapKinds() && client.mapKinds()->of(mapArea(kFirst)) == Drone);
  assert(!*client.mapKindsError() && !client.kindsRefused_);
  assert(!client.targetsTried_ && !client.targetsKnown_ && !client.targets_);
  assert(client.alertAt_ == checkedAt && client.alertDelay_ == nextCheck);

  droneRegion = kSecond;
  const Answer kBrokenOff{200, 0, "target list incomplete or invalid"};
  const Answer kSlowDown{429, 0, "HTTP status"};
  for (const Answer& next : {kBrokenOff, kLost, kNoMemory, kSlowDown}) {
    answer = next;
    client.serviceMapKinds();
    assert(*client.mapKindsError());
    assert(client.mapKinds()->of(mapArea(kFirst)) == Drone);
    assert(!client.mapKinds()->of(mapArea(kSecond)));
    assert(client.kindsRefused_ == (next.status == 429));
  }
  assert(targets(client, kLost) != "" && !client.mapKinds()->of(mapArea(kSecond)));
  targets(client, kGood);   // the list of the own alert brings the kinds too
  assert(client.mapKinds()->of(mapArea(kSecond)) == Drone && !*client.mapKindsError());
  client.setMapKinds(true, mapArea(kFirst));   // another region is enlarged
  assert(!client.mapKinds() && !client.kindsTried_);
  client.serviceMapKinds();
  assert(client.mapKinds()->enlarged() == mapArea(kFirst));
  client.setMapKinds(true, mapArea(kFirst));   // the same settings again: all is kept
  assert(client.mapKinds());
  client.setMapKinds(false);
  assert(!client.mapKinds());
  targets(client, kGood);   // switched off: nothing is kept
  assert(!client.mapKinds());
  droneRegion = 0;
}

// Energy saving (MiniSaving.h) never changes when the alerts, the targets
// and the map are asked again: two panels get the same answers, and only
// one of them saves.
void testSavingKeepsAlertPauses(uint16_t place) {
  MiniClient usual, saving;
  saving.setSaving(true);
  for (MiniClient* client : {&usual, &saving}) chooseNeptun(*client, place);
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

// NEPTUN first; after a failed check siren.pp.ua, soon, with the mark of its
// last list; two minutes later NEPTUN again.
void testNeptunThenSiren() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  for (int i = 0; i < 20; ++i) {   // siren.pp.ua gets no request without need
    check(client, kGood);
    assert(usedUrl == kRegionalUrl && usedPoll && sentTag.empty());
    assert(client.alertServer() == AlertServer::Neptun && client.alertDelay_ == 10000);
  }
  const auto neptunFails = [&client] {
    check(client, Answer{200, 0, "regional body incomplete or invalid"});
    assert(usedUrl == kRegionalUrl);
    assert(client.alertServer() == AlertServer::Siren && client.alertDelay_ == kFirstAlertErrorMs);
    check(client, kGood);   // the first list of siren.pp.ua is read whole
    assert(usedUrl == kSirenUrl && usedPoll && sentTag.empty() && client.alertDelay_ == 10000);
  };
  neptunFails();
  check(client, kGood);
  assert(usedUrl == kSirenUrl && sentTag == "\"mark\"");
  client.source_.since_ -= AlertSource::kReturnMs;   // two minutes later
  check(client, kGood);
  assert(usedUrl == kRegionalUrl && sentTag.empty());
  neptunFails();   // a list of NEPTUN came in between: no old mark is sent
}

// The connection loses most lists of NEPTUN: the changes between the servers
// never end an alert that both still have.
void testChangesKeepTheAlert() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  ownAlert = true;
  check(client, kGood);
  const Answer kCut{200, 0, "regional body incomplete or invalid"};
  for (const Answer& next : {kCut, kGood, kCut, kLost, kCut, kLost, kCut, kGood, kLost, kGood}) {
    ownAlert = textEmpty(next.error);   // a failed list says nothing
    client.source_.since_ -= AlertSource::kReturnMs / 2;
    check(client, next);
    const auto shown = client.regional_.state(millis());
    assert(shown == RegionalDisplay::ReportedActive || shown == RegionalDisplay::StaleActive);
    assert(client.regional_.misses_ == 0);
  }
  ownAlert = false;
}

// "Not changed" keeps the alert and the levels of the map; without a list
// known to the panel it is an error, never an all-clear.
void testNotChanged() {
  const Answer kSame{304, 0, ""};
  MiniClient client;
  chooseSiren(client, kRegion);
  client.setAlertMap(true);
  ownAlert = true;
  redRegion = kRegion;
  check(client, kGood);
  ownAlert = false;       // what the stand-in would say now is not looked at
  redRegion = 0;
  for (int i = 0; i < 20; ++i) check(client, kSame);
  assert(client.regionalDisplay() == RegionalDisplay::ReportedActive);
  assert(client.alertMap()->whole(mapArea(kRegion)) == 2);
  assert(textEmpty(client.alertError_) && client.alertDelay_ == 10000);
  client.regional_.clear();
  check(client, kSame);
  assert(!textEmpty(client.alertError_) && !client.sirenTag_[0]);
  assert(client.regionalDisplay() == RegionalDisplay::Unknown);
}

// A list that was refused has the code 200. It ends nothing, its mark is
// forgotten and NEPTUN is asked again.
void testRefusedList() {
  MiniClient client;
  chooseSiren(client, kRegion);
  ownAlert = true;
  check(client, kGood);
  assert(client.sirenTag_[0]);
  ownAlert = false;
  check(client, Answer{200, 0, "regional JSON"});
  assert(client.regionalDisplay() == RegionalDisplay::ReportedActive && !client.sirenTag_[0]);
  assert(client.alertServer() == AlertServer::Neptun && client.alertDelay_ == kFirstAlertErrorMs);
  check(client, kGood);
  assert(usedUrl == kRegionalUrl && sentTag.empty());
}

// Both servers ask for a pause: the next check waits for the first of them,
// and what the panel knew is neither renewed nor taken as an all-clear.
void testBothServersRefuse() {
  const Answer kRefused{429, 0, "rate limited"};
  MiniClient client;
  client.setAlertRegion(kRegion);
  ownAlert = true;
  check(client, kGood);
  ownAlert = false;
  check(client, kRefused);
  check(client, kRefused);
  assert(!client.source_.ready(millis()) && client.alertDelay_ == AlertSource::kRestMs);
  assert(client.regional_.state(millis() + 60000) == RegionalDisplay::StaleActive);
}

// A community counts for a day. When the day is over, the whole list is read
// again although it has not changed.
void testDayOverReadsAgain() {
  MiniClient client;
  chooseSiren(client, kRegion);
  check(client, kGood);
  strcpy(client.sirenOldest_, "2999-01-01T00:00:00");
  check(client, Answer{304, 0, ""});
  assert(!sentTag.empty());
  strcpy(client.sirenOldest_, "2020-01-01T00:00:00");
  check(client, kGood);
  assert(usedUrl == kSirenUrl && sentTag.empty() && !client.sirenOldest_[0]);
  check(client, kGood);
  assert(!sentTag.empty());
}

// A new place, a district that siren.pp.ua does not know, the map.
void testPlaceDecides() {
  MiniClient client;
  chooseSiren(client, kRegion);
  check(client, kGood);
  assert(client.sirenTag_[0]);
  client.setAlertMap(true);
  assert(!client.sirenTag_[0]);
  check(client, kGood);
  client.setAlertRegion(16);
  assert(!client.sirenTag_[0]);
  client.setAlertDistrict("алчевський", "Алчевський");
  check(client, kLost);
  check(client, kGood);
  assert(usedUrl == kRegionalUrl);
  client.setAlertDistrict("сватівський", "Сватівський");
  check(client, kLost);
  check(client, kGood);
  assert(usedUrl == kSirenUrl);
}
}  // namespace
}  // namespace uspmini

#include "relay_cases.h"

int main() {
  using namespace uspmini;
  testFullListStays(kKyiv);
  testFullListStays(kRegion);
  testNothingTrusted();
  testServersAreIndependent();
  testOnlyTheCheckGoesFirst();
  testTargetsRecoverAlone();
  testAsksForItsRoom(kKyiv);
  testAsksForItsRoom(kRegion);
  testRoomFollowsTheServer();
  testJoinsAgainOnce();
  testBothServersSilent();
  testFailedMapChangesNothing();
  testMapKinds();
  testNeptunThenSiren();
  testChangesKeepTheAlert();
  testNotChanged();
  testRefusedList();
  testBothServersRefuse();
  testDayOverReadsAgain();
  testPlaceDecides();
  testSavingKeepsAlertPauses(kKyiv);
  testSavingKeepsAlertPauses(kRegion);
  testRelayLeavesTheChecks(kKyiv);
  testRelayLeavesTheChecks(kRegion);
  testRelayGivesWay();
  std::puts("PASS: alert requests: certificate lists, a failed map request changes nothing, "
             "map kinds, "
            "energy saving keeps the pauses, NEPTUN and then siren.pp.ua, asks the web page "
            "for its memory, a new join in a bad time, an own alert server changes none of it");
}
