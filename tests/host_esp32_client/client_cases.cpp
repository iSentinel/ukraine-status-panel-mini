// Host test of the time limits of a download on the ESP32 boards (#341).
// tests/test_esp32_client.py cuts the lookup and both clients out of
// src/MiniClient.cpp into client_code.inc; fake_core.h stands in for the
// network library.
#include <cassert>
#include <cstdio>

#include "MiniFailSteps.h"
#include "MiniNameLookup.h"
#include "MiniPollPolicy.h"
#include "MiniPowerBudget.h"
#include "fake_core.h"

namespace uspmini {
namespace {
constexpr uint32_t kHandshakeMs = 10000, kHttpMs = 6000;
#include "client_code.inc"

// The limits of the alert map's own request (kTargets... in MiniClient.cpp).
constexpr uint32_t kConnectMs = 3000, kAnswerMs = 4000;

// One request: how it is opened, and when each part ended.
struct Request {
  DeadlineState state;
  DeadlineClient client{state};
  uint32_t started = millis();

  Request() {
    state.budget = kConnectMs;
    state.httpBudget = kAnswerMs;
  }
  bool open() { return client.connect("server", 443, 5000) != 0; }
  uint32_t took() const { return millis() - started; }
};

Network slow(uint32_t lookup, uint32_t tcp, uint32_t tls) {
  Network result;
  result.addressKnown = false;
  result.lookupMs = lookup;
  result.tcpMs = tcp;
  result.tlsMs = tls;
  return result;
}

// Each of the three steps can be slow; together they have one limit.
void testOneLimitToConnect() {
  net = slow(400, 300, 900);
  Request good;
  assert(good.open() && good.took() >= 1600 && good.took() <= 1610);
  assert(good.client.handshakeMs() == good.took());

  assert(good.state.step == FailStep::Answer);

  struct Case { Network net; FailStep step; };   // and the step that is noted
  const Case cases[] = {
      {slow(kNever, 0, 0), FailStep::Name},             // no answer from the name server
      {slow(9000, 0, 0), FailStep::Name},               // it comes much too late
      {slow(100, 60000, 0), FailStep::Connection},      // the server does not take the connection
      {slow(100, 100, 60000), FailStep::Tls},           // it takes it and then says nothing
      {slow(2000, 2000, 2000), FailStep::Connection},   // every step alone would be in time
      {slow(1400, 1400, 1400), FailStep::Tls},
      {slow(2998, 0, 60000), FailStep::Tls},
      {slow(2999, 60000, 0), FailStep::Connection},     // the address comes in the last moment
  };
  for (const Case& next : cases) {
    net = next.net;
    Request late;
    assert(!late.open() && late.state.step == next.step);
    assert(late.took() >= kConnectMs && late.took() <= kConnectMs + 5);
  }
}

// An address the library still has costs no time; a name that does not
// exist ends the request at once.
void testLookupAnswers() {
  net = Network{};
  Request known;
  assert(known.open() && known.took() == 0);

  net = slow(50, 0, 0);
  net.nameExists = false;
  Request missing;
  assert(!missing.open() && missing.took() < 60 && missing.state.step == FailStep::Name);
}

// The answer to a question the panel gave up on must not serve the next one.
void testLateAddressIsIgnored() {
  net = slow(3500, 0, 0);
  Request first;
  assert(!first.open());
  const uint32_t firstAddress = nextAddress - 1;
  net.lookupMs = 1000;   // the old answer comes 500 ms before the new one
  Request second;
  assert(second.open() && second.took() >= 1000);
  assert(second.client.address == firstAddress + 1);
}

// No time left before the first step: nothing is asked. The core would
// take a limit of 0 for its default of 30 seconds.
void testNothingLeft() {
  net = Network{};
  Request late;
  delay(kConnectMs);
  const uint32_t before = nextAddress;
  assert(!late.open() && nextAddress == before && late.took() == kConnectMs);
}

// The connection comes exactly when the time is over: it is closed again
// and no handshake starts.
void testConnectedAtTheLimit() {
  net = Network{};
  net.tcpMs = kConnectMs;
  Request late;
  assert(!late.open() && late.took() == kConnectMs);
  assert(net.handshakes == 0 && !late.client.open);
  assert(late.client.lastTlsError() == -1);

  net = Network{};
  net.tcpMs = kConnectMs - 1;   // one millisecond is left: it may try
  Request last;
  assert(last.open() && net.handshakes == 1);
}

// The server stops in the middle of a header line, or sends it too slowly.
void testHeaderLineEndsInTime() {
  for (uint32_t stall : {0u, 1u}) {
    net = Network{};
    net.answer = "HTTP/1.1 200 OK\n";
    net.byteMs = stall ? 200 : 390;
    if (stall) net.stopsAfter = 15;
    Request slowLine;
    assert(slowLine.open());
    const std::string line = slowLine.client.readStringUntil('\n');
    assert(line.size() < net.answer.size() - 1 + stall);
    assert(slowLine.client.expired() && slowLine.took() <= kAnswerMs + 2);
  }
  net = Network{};
  net.answer = "HTTP/1.1 200 OK\n";
  net.byteMs = 10;
  Request good;
  assert(good.open() && good.client.readStringUntil('\n') == "HTTP/1.1 200 OK");
}

// The server does not take the request itself.
void testWriteEndsInTime() {
  net = Network{};
  net.writeMs = 60000;
  Request stuck;
  assert(stuck.open());
  delay(1500);
  const uint8_t text[4] = {};
  assert(stuck.client.write(text, sizeof(text)) == 0);
  assert(stuck.took() == kAnswerMs);
  assert(stuck.client.write(text, sizeof(text)) == 0 && stuck.took() == kAnswerMs);
}

// The SvitloBot request (#489): plain HTTP, 2 s to connect and 2 s for the
// answer. It may start only when kSvitlobotWorstMs are left before the next
// alert check, so it must never take longer, or the check comes late.
struct PlainRequest {
  DeadlineState state;
  PlainDeadlineClient client{state};
  uint32_t started = millis();

  PlainRequest() {
    state.budget = kSvitlobotTimeoutMs;
    state.httpBudget = kSvitlobotTimeoutMs;
  }
  bool open() { return client.connect("server", 80, 5000) != 0; }
  uint32_t took() const { return millis() - started; }
};

// A slow answer of the name server does not add to the time to connect.
void testPlainOneLimitToConnect() {
  const Network cases[] = {slow(kNever, 0, 0), slow(12000, 0, 0), slow(400, 60000, 0),
                           slow(1999, 60000, 0), slow(1200, 1200, 0), slow(0, kNever, 0)};
  for (const Network& next : cases) {
    net = next;
    const uint32_t lastCheck = millis() - 4000;   // the next one: in 6 s
    assert(fitsBeforeCheck(millis(), lastCheck, 10000, kSvitlobotWorstMs));
    PlainRequest late;
    assert(!late.open());
    assert(late.took() >= kSvitlobotTimeoutMs && late.took() <= kSvitlobotTimeoutMs + 5u);
    assert(millis() - lastCheck < 10000);
  }
  net = slow(400, 300, 0);
  PlainRequest good;
  assert(good.open() && good.took() >= 700 && good.took() <= 705 && net.handshakes == 0);

  net = slow(50, 0, 0);
  net.nameExists = false;
  PlainRequest missing;
  assert(!missing.open() && missing.took() < 60);
}

// Many bytes, each of them in time, do not keep the request open.
void testPlainAnswerEndsInTime() {
  net = slow(1000, 900, 0);
  net.answer = "HTTP/1.1 200 OK\n";
  net.byteMs = 390;
  PlainRequest slowLine;
  assert(slowLine.open());
  slowLine.client.setTimeout(kSvitlobotTimeoutMs);   // as HTTPClient does
  assert(slowLine.client.readStringUntil('\n').size() < net.answer.size() - 1);
  assert(!slowLine.client.connected() && slowLine.took() < kSvitlobotWorstMs - 1900);

  net.byteMs = 10;
  PlainRequest good;
  assert(good.open() && good.client.readStringUntil('\n') == "HTTP/1.1 200 OK");
}

// A server that takes the connection but does not read the request, or reads
// it in small parts: sending and the answer share one limit.
void testPlainWriteEndsInTime() {
  const uint8_t request[200] = {};
  const size_t rooms[] = {0, 50, 1};         // nothing, one part, byte by byte
  const uint32_t pauses[] = {kNever, kNever, 100};
  for (int i = 0; i < 3; ++i) {
    net = slow(1000, 900, 0);
    net.sendRoom = rooms[i];
    net.roomMs = pauses[i];
    PlainRequest stuck;
    assert(stuck.open());
    assert(stuck.client.write(request, sizeof(request)) < sizeof(request));
    assert(stuck.client.expired() && !stuck.client.connected());
    assert(stuck.took() <= 2u * kSvitlobotTimeoutMs + 5u && stuck.took() < kSvitlobotWorstMs);
  }

  net = Network{};
  net.sendRoom = 50;   // in four parts, 100 ms apart
  net.roomMs = 100;
  PlainRequest parts;
  assert(parts.open() && parts.client.write(request, sizeof(request)) == sizeof(request));
  assert(net.sentBytes == sizeof(request) && parts.took() <= 310);

  net = Network{};
  net.sendError = ECONNRESET;   // a broken connection ends at once
  PlainRequest broken;
  assert(broken.open() && broken.client.write(request, sizeof(request)) == 0);
  assert(broken.took() == 0);
}

void runAll() {
  testOneLimitToConnect();
  testLookupAnswers();
  testLateAddressIsIgnored();
  testNothingLeft();
  testConnectedAtTheLimit();
  testHeaderLineEndsInTime();
  testWriteEndsInTime();
  testPlainOneLimitToConnect();
  testPlainAnswerEndsInTime();
  testPlainWriteEndsInTime();
}
}  // namespace
}  // namespace uspmini

int main() {
  uspmini::runAll();
  clockMs = UINT32_MAX - 2000;   // millis() starts again from 0 meanwhile
  uspmini::runAll();
  std::puts("PASS: ESP32 downloads: address, connection, handshake and answer end in time");
}
