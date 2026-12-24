// Host test of the requests to the two alert servers: the check of Kyiv
// (Kyiv Digital), the check of a region and the target list (both NEPTUN).
// tests/test_alert_requests.py cuts the real functions out of
// src/MiniClient.cpp into alert_code.inc and builds them together with the
// stand-ins below. They note the certificate list of each request and give
// the next answer.
#define USP_MINI_TARGETS 1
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
} alertSession;

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  const char* trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};
template<template<class> class Parser, class Out> struct ParserSink {
  ParserSink(RegionalChoice, Out&, size_t, const char*) {}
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

// As in the firmware, a request refused before it starts sets only the
// HTTP code to 0 and leaves the TLS error of the request before.
template<class Sink> bool fetchBody(const FetchRequest& rq, Sink&, const FetchReport& out) {
  usedTrust = rq.trust;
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
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testFullListStays(kKyiv);
  testFullListStays(kRegion);
  testNothingTrusted();
  testServersAreIndependent();
  testTargetsRecoverAlone();
  std::puts("PASS: alert requests: short list, full list after an unknown chain");
}
