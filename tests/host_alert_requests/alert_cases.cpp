// Host test of the requests to the alert servers: the check of Kyiv
// (Kyiv Digital and siren.pp.ua), the check of a region (siren.pp.ua and
// NEPTUN), the target list and the request of the alert map (both NEPTUN).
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

#define private public   // the test starts single requests
#include "MiniData.h"
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniRegionalTargets.h"
#include "MiniSirenAlerts.h"
#include "MiniTrustDer.h"   // the real numbers of the certificate lists
#include "TlsGate.h"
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

// The alert check and the target list have their own lists, but both have a
// full one and a short one: only this choice is looked at here.
const char* listName(TrustRef list) {
  if (list == kAlertRoots || list == kWeatherRoots) return "full list";
  if (list == kAlertGoogleRoots || list == kWeatherX1 || list == kGoogleRsaRoot)
    return "short list";
  return "none";
}

const char kAlertUrl[] = "kyiv";
const char kRegionalUrl[] = "region";
const char kTargetsUrl[] = "targets";
constexpr size_t kRegionalMax = 65535;
constexpr uint32_t kSirenMaxAgeSec = 60;
constexpr int HTTP_CODE_NOT_MODIFIED = 304;
constexpr uint16_t kTargetsRx = 4096;
constexpr uint32_t kTargetsPollMs = 90000, kUnplacedWaitMs = 60000;
constexpr uint32_t kTargetsRetryMs = 180000, kTargetsConnectMs = 3000;
constexpr uint32_t kTargetsHttpMs = 4000, kTargetsFreshMs = 300000;
constexpr uint32_t kTargetsWorstMs = 7500, kTargetsMinBlock = 12288;
uint32_t platformMaxFreeBlock() { return 20000; }

struct SessionCache {
  void clear() {}
} alertSession, neptunSession;
LinkWatch g_linkWatch;   // the record of the real one (tests/test_link_watch.cpp)

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  TrustRef trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  bool alertPoll = false;
  bool rsaOnly = false;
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
TrustRef usedRoots{};    // the same list itself
bool usedRsa = false;    // the last request asked for the RSA certificate
bool usedPoll = false;   // the last request may start with less memory
waitingclients::Room askedRoom;   // what the last check asked the web page for
void webPortalMakeRoom(const waitingclients::Room& need) { askedRoom = need; }
bool pageBusy = false;   // the web page needs the connection now
bool webPortalNeedsNetwork() { return pageBusy; }
enum class Rejoin : uint8_t { NotNow, Refused, Accepted };   // as in Net.h
Rejoin rejoin = Rejoin::Accepted;
unsigned rejoins = 0;    // how often the panel was asked to join again
Rejoin netRejoin() { ++rejoins; return rejoin; }
bool kyivAlert = false;  // Kyiv Digital reports an alert with drones
uint16_t redRegion = 0;  // the list has this region in red (0: none)
uint16_t droneRegion = 0;   // the target list has a drone there (0: none)

// As in the firmware, a request refused before it starts sets only the
// HTTP code to 0 and leaves the TLS error of the request before.
template<class Sink> bool fetchBody(const FetchRequest& rq, Sink&, const FetchReport& out) {
  usedUrl = rq.url;
  sentTag = rq.tag ? rq.tag : "";
  if (rq.tag && answer.status == 200) strcpy(rq.tag, "\"mark\"");
  usedTrust = listName(rq.trust);
  usedRoots = rq.trust;
  usedRsa = rq.rsaOnly;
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
  deserializeJson(doc, kyivAlert
      ? "{\"current\":{\"state\":1,\"created_at\":\"2026-12-30 21:23:47\",\"causes\":[\"drone\"]}}"
      : "{\"current\":{\"state\":0,\"created_at\":\"\",\"causes\":[]}}");
  return fetchBody(rq, doc, out);
}
}  // namespace

// Not looked at here: the age of the target list, the free memory.
bool MiniClient::targetsUsable() const { return true; }
void MiniClient::yieldSports() {}   // the sports files: test_sports_schedule.py
bool MiniClient::lowPriorityReady(uint32_t) const { return true; }

#include "alert_code.inc"

namespace {
const std::string kShort = listName(kAlertGoogleRoots);
const std::string kFull = listName(kAlertRoots);
constexpr uint16_t kKyiv = 31, kRegion = 22;
const std::string kSirenUrl = "https://siren.pp.ua/uasiren/v1/regions/22/alerts?scope=all";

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

// Choose a place and ask only one server about it: Kyiv Digital or NEPTUN.
void chooseOneServer(MiniClient& client, uint16_t place) {
  client.setAlertRegion(place);
  const AlertServer only = place == kKyiv ? AlertServer::Kyiv : AlertServer::Neptun;
  client.source_.reset(only, only);
}

// Choose a place that siren.pp.ua knows: it is asked first.
void chooseSiren(MiniClient& client, uint16_t place) {
  client.setAlertRegion(place);
  assert(client.alertServer() == AlertServer::Siren);
}

// One failed check at most, then the full list for good.
void testFullListStays(uint16_t place) {
  MiniClient client;
  chooseOneServer(client, place);
  for (const Answer& next : {kGood, kNoMemory, kLost, kUntrusted})
    assert(check(client, next) == kShort);
  for (const Answer& next : {kNoMemory, kNoMemory, kGood, kLost, kGood})
    assert(check(client, next) == kFull);
}

// Neither list can check the chain: they take turns.
void testNothingTrusted() {
  MiniClient client;
  chooseOneServer(client, kKyiv);
  for (int round = 0; round < 3; ++round) {
    assert(check(client, kUntrusted) == kShort);
    assert(check(client, kUntrusted) == kFull);
  }
}

// Kyiv Digital is asked for its RSA certificate with the root of that one.
// When the server has none any more or its chain ends elsewhere, the next
// check lets the server choose, with the full list. Nobody else is asked so.
void testKyivAsksForRsa() {
  const Answer kNoRsa{-1, kServerRefusedOffer, "TLS refused"};
  for (const Answer& next : {kNoRsa, kUntrusted}) {
    MiniClient client;
    chooseOneServer(client, kKyiv);
    check(client, next);
    assert(usedRoots == kGoogleRsaRoot && usedRsa);
    for (int i = 0; i < 2; ++i) {
      check(client, kGood);
      assert(usedRoots == kAlertRoots && !usedRsa);
    }
    chooseOneServer(client, kRegion);
    check(client, kGood);
    assert(usedRoots == kAlertGoogleRoots && !usedRsa);
  }
  MiniClient region;
  chooseSiren(region, kRegion);
  check(region, kGood);
  assert(usedRoots == kWeatherX1 && !usedRsa);
}

// Only the alert check itself may start with less free memory. The target
// list and the map use the same certificates, but they wait (issue #307).
void testOnlyTheCheckGoesFirst() {
  MiniClient client;
  assert(check(client, kGood) == kShort && usedPoll);
  chooseOneServer(client, kRegion);
  assert(check(client, kGood) == kShort && usedPoll);
  assert(targets(client, kGood) == kShort && !usedPoll);
  client.serviceAlertMap();
  assert(usedTrust == kShort && !usedPoll);
}

// Each server keeps its own choice through changes of the region.
void testServersAreIndependent() {
  MiniClient client;
  chooseOneServer(client, kKyiv);
  assert(check(client, kUntrusted) == kShort);
  chooseOneServer(client, kRegion);
  assert(check(client, kUntrusted) == kShort);
  assert(check(client, kGood) == kFull);
  chooseOneServer(client, kKyiv);
  assert(check(client, kUntrusted) == kFull);
  assert(check(client, kGood) == kShort);
  chooseOneServer(client, kRegion);
  assert(check(client, kGood) == kFull);
}

// Only the target list meets the other chain: its next request has the
// full list, without a failed alert check.
void testTargetsRecoverAlone() {
  MiniClient client;
  chooseOneServer(client, kRegion);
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
  chooseOneServer(client, place);
  const auto asksFor = [&client](const Answer& next, uint32_t free) {
    answer = next;
    client.serviceAlertCheck(millis());
    return askedRoom.free == free && askedRoom.block == 6400;
  };
  assert(asksFor(kGood, kShortNeed) && asksFor(kNoMemory, kShortNeed));
  assert(asksFor(kUntrusted, kShortNeed));   // the full list from here on
  assert(asksFor(kGood, kFullNeed) && asksFor(kGood, kFullNeed));
}

// After 10 minutes without an answer the panel joins the network again,
// not at every next check, and not while the web page needs the
// connection. When it was not the time for a join, the next check asks again (#436).
void testJoinsAgainOnce() {
  MiniClient client;
  chooseOneServer(client, kKyiv);
  g_linkWatch = LinkWatch();
  rejoins = 0;
  const auto lost = [&client] {
    check(client, kLost);
    return rejoins;
  };
  assert(lost() == 0 && lost() == 0);
  hostMillis += 299000;
  assert(lost() == 0);
  hostMillis += 299000;
  assert(lost() == 0);   // two seconds too early
  hostMillis += 2000;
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
  assert(lost() == 2);
  hostMillis += 299000;
  assert(lost() == 2);
  hostMillis += 299000;
  assert(lost() == 2);
  hostMillis += 2000;
  assert(lost() == 3 && g_linkWatch.joins() == 1);
}

// A region with two servers: both have to stay silent. siren.pp.ua alone is not
// enough, also when the checks of the other one were not sent for lack of
// memory or broke off for another reason.
void testBothServersSilent() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  g_linkWatch = LinkWatch();
  rejoins = 0;
  for (const Answer& between : {kNoMemory, kUntrusted}) {
    check(client, kLost);
    assert(usedUrl == kSirenUrl);
    while (client.source_.server() == AlertServer::Neptun) check(client, between);
    check(client, kLost);
    assert(usedUrl == kSirenUrl && rejoins == 0);
    check(client, kGood);
    client.source_.reset(AlertServer::Siren, AlertServer::Neptun);
  }
  for (int minute = 0; minute < 10; ++minute) {
    check(client, kLost);
    hostMillis += 60000;
  }
  assert(rejoins == 0);
  check(client, kLost);
  assert(rejoins == 1);
}

// The memory is that of the server which the check goes to, also when this
// check is the one that returns to siren.pp.ua.
void testRoomFollowsTheServer() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  check(client, kUntrusted);   // siren.pp.ua needs its full list from here on
  assert(usedUrl == kSirenUrl && askedRoom.free == kShortNeed);
  check(client, kGood);
  assert(usedUrl == kRegionalUrl && askedRoom.free == kShortNeed);
  client.source_.since_ -= AlertSource::kReturnMs;
  client.alertRx_ = 8192;      // for a long record of NEPTUN
  check(client, kGood);
  assert(usedUrl == kSirenUrl && askedRoom.free == kFullNeed && client.alertRx_ == 4096);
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
  for (MiniClient* client : {&usual, &saving}) chooseOneServer(*client, place);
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

// siren.pp.ua first, with the short request for the place and its mark; NEPTUN
// after a failed check, and siren.pp.ua again two minutes later.
void testSirenThenNeptun() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  check(client, kGood);
  assert(usedUrl == kSirenUrl && usedPoll && sentTag.empty());
  for (int i = 0; i < 20; ++i) {   // NEPTUN gets no alert check without need
    check(client, kGood);
    assert(usedUrl == kSirenUrl && sentTag == "\"mark\"" && client.alertDelay_ == 10000);
  }
  check(client, Answer{503, 0, "HTTP status"});
  assert(client.alertServer() == AlertServer::Neptun && client.alertDelay_ == kFirstAlertErrorMs);
  check(client, kGood);
  assert(usedUrl == kRegionalUrl && sentTag.empty());
  client.source_.since_ -= AlertSource::kReturnMs;
  check(client, kGood);
  assert(usedUrl == kSirenUrl && sentTag.empty());
  client.setAlertDistrict("ізюмський", "Ізюмський");
  check(client, kGood);
  assert(usedUrl.find("/regions/" + std::to_string(sirenDistrict(kRegion, "ізюмський")) + "/alerts") !=
         std::string::npos);
}

// The short answer has no levels of the other regions: the map asks NEPTUN
// itself, but takes them from the check while that goes to NEPTUN.
void testMapBesideThePlace() {
  constexpr uint16_t kOther = 12;
  MiniClient client;
  client.setAlertRegion(kRegion);
  client.setAlertMap(true);
  redRegion = kOther;
  check(client, kGood);
  assert(!client.alertMap());
  answer = kGood;
  client.serviceAlertMap();
  assert(usedUrl == kRegionalUrl && client.alertMap()->whole(mapArea(kOther)) == 2);
  check(client, kLost);   // from here on the checks go to NEPTUN
  redRegion = 16;
  client.mapStore_.clear();
  check(client, kGood);
  assert(client.alertMap()->whole(mapArea(16)) == 2);
  redRegion = 0;
}

// The map asks the same server as the second alert check. After an answer 403
// or 429 to that check the map waits for the end of the pause too, with both of
// its requests (levels and threat signs), while the checks go on with
// siren.pp.ua.
void testMapKeepsThePause(int status) {
  MiniClient client;
  client.setAlertRegion(kRegion);
  client.setAlertMap(true);
  client.setMapKinds(true);
  // Two seconds after a good alert check: the best moment for the map.
  const auto dueAt = [&client](uint32_t now) {
    client.alertAt_ = now - 2000;
    client.alertDelay_ = 10000;
    return client.alertMapDue(now);
  };
  const auto kindsDueAt = [&client](uint32_t now) {
    client.alertAt_ = now - 2000;
    client.alertDelay_ = 10000;
    return client.mapKindsDue(now);
  };
  check(client, kGood);
  assert(dueAt(millis()) && kindsDueAt(millis()));
  check(client, Answer{503, 0, "HTTP status"});
  check(client, Answer{status, 0, "HTTP status"});
  assert(usedUrl == kRegionalUrl && client.alertServer() == AlertServer::Siren);
  const uint32_t refused = client.alertAt_;
  assert(!dueAt(refused + 7000) && !dueAt(refused + AlertSource::kRestMs - 1));
  assert(!kindsDueAt(refused + 7000) && !kindsDueAt(refused + AlertSource::kRestMs - 1));
  check(client, kGood);
  assert(usedUrl == kSirenUrl);
  assert(dueAt(refused + AlertSource::kRestMs));
  assert(kindsDueAt(refused + AlertSource::kRestMs));
  // The map's own refusal keeps its longer pause.
  answer = Answer{status, 0, "HTTP status"};
  client.serviceAlertMap();
  const uint32_t mapRefused = client.mapAt_;
  assert(!dueAt(mapRefused + 599999) && dueAt(mapRefused + 600000));
}

// The list of targets during the own alert comes from NEPTUN too and keeps the
// same pause.
void testTargetsKeepThePause(int status) {
  MiniClient client;
  client.setAlertRegion(kRegion);
  const auto dueAt = [&client](uint32_t now) {
    client.alertAt_ = now - 2000;
    client.alertDelay_ = 10000;
    return client.targetsDue(now);
  };
  ownAlert = true;
  check(client, kGood);
  assert(dueAt(millis()));
  check(client, Answer{503, 0, "HTTP status"});
  check(client, Answer{status, 0, "HTTP status"});
  assert(usedUrl == kRegionalUrl);
  const uint32_t refused = client.alertAt_;
  check(client, kGood);
  assert(!dueAt(refused + 7000) && !dueAt(refused + AlertSource::kRestMs - 1));
  assert(dueAt(refused + AlertSource::kRestMs));
  ownAlert = false;
}

// An alert ends only a minute after the place left the good answers; failed
// checks of both servers in between do not count.
void testSilenceEndsNothing() {
  MiniClient client;
  client.setAlertRegion(kRegion);
  ownAlert = true;
  check(client, kGood);
  ownAlert = false;
  for (int i = 0; i < 6; ++i) check(client, i % 2 ? kLost : Answer{503, 0, "HTTP status"});
  assert(client.regional_.misses_ == 0);
  assert(client.regionalDisplay() == RegionalDisplay::ReportedActive);
  client.source_.reset(AlertServer::Siren, AlertServer::Neptun);
  check(client, kGood);
  assert(client.regional_.misses_ == 1 && client.regionalDisplay() == RegionalDisplay::StaleActive);
}

// The connection loses most answers of siren.pp.ua: the changes between the servers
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

// "Not changed" keeps the alert; without a list
// known to the panel it is an error, never an all-clear.
void testNotChanged() {
  const Answer kSame{304, 0, ""};
  MiniClient client;
  chooseSiren(client, kRegion);
  ownAlert = true;
  check(client, kGood);
  ownAlert = false;       // what the stand-in would say now is not looked at
  for (int i = 0; i < 20; ++i) check(client, kSame);
  assert(client.regionalDisplay() == RegionalDisplay::ReportedActive);
  assert(textEmpty(client.alertError_) && client.alertDelay_ == 10000);
  client.regional_.clear();
  check(client, kSame);
  assert(!textEmpty(client.alertError_) && !client.sirenTag_[0]);
  assert(client.regionalDisplay() == RegionalDisplay::Unknown);
}

// A list that was refused has the code 200. It ends nothing, its mark is
// forgotten and NEPTUN is asked.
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

const std::string kKyivBackupUrl = "https://siren.pp.ua/uasiren/v1/regions/31/alerts?scope=all";

// One check, ten seconds after the one before.
Alert checkLater(MiniClient& client, const Answer& next) {
  hostMillis += 10000;
  check(client, next);
  return client.alert();
}

// Kyiv Digital is silent: siren.pp.ua is asked about the whole city, also when a
// district of an earlier region is still in the settings. Its first failure
// is followed by a second try. A good answer of Kyiv Digital ends the backup.
void testKyivThenSiren() {
  MiniClient client;
  client.setAlertDistrict("ізюмський", "Ізюмський");
  assert(checkLater(client, kGood) == Alert::Clear && usedUrl == kAlertUrl);
  check(client, kLost);
  assert(client.alertServer() == AlertServer::Siren && client.alertDelay_ == kFirstAlertErrorMs);
  check(client, Answer{503, 0, "HTTP status"});
  assert(usedUrl == kKyivBackupUrl && client.alertServer() == AlertServer::Siren);
  assert(client.alertDelay_ == AlertSource::kSoonMs && client.alert() == Alert::Clear);
  assert(checkLater(client, kGood) == Alert::Clear && usedUrl == kKyivBackupUrl);
  assert(checkLater(client, kGood) == Alert::Clear && sentTag == "\"mark\"");
  client.source_.since_ -= AlertSource::kReturnMs;
  assert(checkLater(client, kGood) == Alert::Clear && usedUrl == kAlertUrl);
  assert(!client.sirenTag_[0]);
}

// The alert goes on although Kyiv Digital is silent, with the causes it named.
// siren.pp.ua ends it only after a whole minute without an alert.
void testKyivAlertOverTheBackup() {
  MiniClient client;
  kyivAlert = ownAlert = true;
  assert(checkLater(client, kGood) == Alert::Active);
  checkLater(client, kLost);
  for (int i = 0; i < 3; ++i) assert(checkLater(client, kGood) == Alert::Active);
  assert(usedUrl == kKyivBackupUrl && client.threats() == Drone);
  ownAlert = false;
  for (int i = 0; i < 6; ++i) {
    const Alert shown = checkLater(client, kGood);
    assert(shown == Alert::Active || shown == Alert::StaleActive);
  }
  assert(checkLater(client, kGood) == Alert::Clear && !client.threats());
  kyivAlert = false;
}

// An alert that starts while Kyiv Digital is silent is shown at once. Its
// kinds are not known.
void testKyivAlertStartsOnTheBackup() {
  MiniClient client;
  checkLater(client, kGood);
  checkLater(client, kLost);
  assert(checkLater(client, kGood) == Alert::Clear);
  ownAlert = true;
  assert(checkLater(client, kGood) == Alert::Active && !client.threats());
  ownAlert = false;
}

// Silence of both servers is never an all-clear, and "no alert" from
// siren.pp.ua after a pause has to hold for a whole minute as well.
void testKyivSilence() {
  MiniClient client;
  kyivAlert = true;
  checkLater(client, kGood);
  kyivAlert = false;
  for (int i = 0; i < 12; ++i) {
    const Alert shown = checkLater(client, kLost);
    assert(shown == Alert::Active || shown == Alert::StaleActive);
  }
  MiniClient quiet;
  checkLater(quiet, kGood);
  for (int i = 0; i < 4; ++i) checkLater(quiet, kLost);
  assert(quiet.alert() == Alert::Unknown);
  quiet.source_.reset(AlertServer::Siren, AlertServer::Siren);
  for (int i = 0; i < 6; ++i) assert(checkLater(quiet, kGood) == Alert::Unknown);
  assert(checkLater(quiet, kGood) == Alert::Clear);
}

// siren.pp.ua is silent for `gap` ms after `lists` good lists without Kyiv. An all-clear
// that is still fresh goes on; an older one is earned again from the start,
// also when the next answers only say "not changed" (`next`).
void testKyivBackupGap(uint32_t gap, int lists, const Answer& next) {
  MiniClient client;
  client.source_.reset(AlertServer::Siren, AlertServer::Siren);
  client.alerts_.accept(lists > 6, millis());   // an alert before a whole minute of lists
  for (int i = 0; i < lists; ++i) checkLater(client, kGood);
  assert(client.alert() == Alert::Clear);
  hostMillis += gap - 10000;
  const Alert first = checkLater(client, next);
  if (gap < AlertState::kFreshMs) {
    assert(first == Alert::Clear);
    return;
  }
  assert(first == Alert::Unknown);
  for (int i = 0; i < 5; ++i) assert(checkLater(client, next) == Alert::Unknown);
  assert(checkLater(client, next) == Alert::Clear);
  hostMillis += gap;
  ownAlert = true;   // an alert counts at once, whatever the gap
  assert(checkLater(client, kGood) == Alert::Active);
  ownAlert = false;
}

// The panel joins the network again only when both servers of Kyiv are silent.
void testKyivJoin() {
  MiniClient client;
  g_linkWatch = LinkWatch();
  rejoins = 0;
  rejoin = Rejoin::Accepted;
  checkLater(client, kGood);
  for (int i = 0; i < 3; ++i) {   // only Kyiv Digital is silent
    checkLater(client, kLost);
    assert(usedUrl == kAlertUrl);
    checkLater(client, kGood);
    assert(usedUrl == kKyivBackupUrl && rejoins == 0);
    client.source_.since_ -= AlertSource::kReturnMs;
  }
  // Both are silent: the join comes 10 minutes after the first silent check.
  for (int i = 0; i < 60; ++i) checkLater(client, kLost);
  assert(usedUrl == kKyivBackupUrl && rejoins == 0);
  checkLater(client, kLost);
  assert(rejoins == 1);
}

// Two silent times of Kyiv Digital: the all-clear of the first one does not
// end the alert that began in between.
void testKyivBackupStartsAfresh() {
  MiniClient client;
  checkLater(client, kGood);
  checkLater(client, kLost);
  for (int i = 0; i < 8; ++i) checkLater(client, kGood);   // siren.pp.ua: no alert
  assert(client.regional_.clear_);
  client.source_.since_ -= AlertSource::kReturnMs;
  kyivAlert = true;
  assert(checkLater(client, kGood) == Alert::Active && usedUrl == kAlertUrl);
  checkLater(client, kLost);
  assert(checkLater(client, kGood) == Alert::Active && usedUrl == kKyivBackupUrl);
  assert(client.regional_.misses_ == 1);
  kyivAlert = false;
}

// A new place, a district that siren.pp.ua does not know.
void testPlaceDecides() {
  MiniClient client;
  chooseSiren(client, kRegion);
  check(client, kGood);
  assert(client.sirenTag_[0]);
  client.setAlertRegion(16);
  assert(!client.sirenTag_[0]);
  client.setAlertDistrict("алчевський", "Алчевський");
  check(client, kLost);
  check(client, kGood);
  assert(usedUrl == kRegionalUrl);
  client.setAlertDistrict("сватівський", "Сватівський");
  check(client, kGood);
  assert(usedUrl.find("/uasiren/v1/regions/") != std::string::npos);
}
}  // namespace
}  // namespace uspmini

#include "relay_cases.h"

int main() {
  using namespace uspmini;
  testFullListStays(kKyiv);
  testFullListStays(kRegion);
  testNothingTrusted();
  testKyivAsksForRsa();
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
  testSirenThenNeptun();
  testMapBesideThePlace();
  testMapKeepsThePause(403);
  testMapKeepsThePause(429);
  testTargetsKeepThePause(403);
  testTargetsKeepThePause(429);
  testSilenceEndsNothing();
  testChangesKeepTheAlert();
  testNotChanged();
  testRefusedList();
  testBothServersRefuse();
  testDayOverReadsAgain();
  testPlaceDecides();
  testKyivThenSiren();
  testKyivAlertOverTheBackup();
  testKyivAlertStartsOnTheBackup();
  testKyivSilence();
  testKyivBackupStartsAfresh();
  testKyivJoin();
  for (const Answer& next : {kGood, Answer{304, 0, ""}})
    for (uint32_t gap : {29999u, 30000u, 40000u, 65000u, 65001u})
      for (int lists : {2, 7}) testKyivBackupGap(gap, lists, next);
  testSavingKeepsAlertPauses(kKyiv);
  testSavingKeepsAlertPauses(kRegion);
  testRelayLeavesTheChecks(kKyiv);
  testRelayLeavesTheChecks(kRegion);
  testRelayGivesWay();
  std::puts("PASS: alert requests: certificate lists, a failed map request changes nothing, "
             "map kinds, "
            "energy saving keeps the pauses, siren.pp.ua and then NEPTUN, "
            "siren.pp.ua behind Kyiv Digital, asks the web page "
            "for its memory, a new join in a bad time, an own alert server changes none of it");
}
