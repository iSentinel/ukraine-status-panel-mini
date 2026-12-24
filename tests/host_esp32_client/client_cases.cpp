// Host test of the time limits of a download on the ESP32 boards (#341).
// tests/test_esp32_client.py cuts the lookup and the TLS client out of
// src/MiniClient.cpp into client_code.inc; fake_core.h stands in for the
// network library.
#include <cassert>
#include <cstdio>

#include "MiniNameLookup.h"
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

  const Network cases[] = {
      slow(kNever, 0, 0),        // no answer from the name server
      slow(9000, 0, 0),          // it comes much too late
      slow(100, 60000, 0),       // the server does not take the connection
      slow(100, 100, 60000),     // it takes it and then says nothing
      slow(2000, 2000, 2000),    // every step alone would be in time
      slow(1400, 1400, 1400),
      slow(2998, 0, 60000),
      slow(2999, 60000, 0),      // the address comes in the last moment
  };
  for (const Network& next : cases) {
    net = next;
    Request late;
    assert(!late.open());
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
  assert(!missing.open() && missing.took() < 60);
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

void runAll() {
  testOneLimitToConnect();
  testLookupAnswers();
  testLateAddressIsIgnored();
  testNothingLeft();
  testConnectedAtTheLimit();
  testHeaderLineEndsInTime();
  testWriteEndsInTime();
}
}  // namespace
}  // namespace uspmini

int main() {
  uspmini::runAll();
  clockMs = UINT32_MAX - 2000;   // millis() starts again from 0 meanwhile
  uspmini::runAll();
  std::puts("PASS: ESP32 downloads: address, connection, handshake and answer end in time");
}
