// Host test of the time limit of an HTTPS answer on the Ultra (#488).
// tests/test_esp8266_client.py cuts the TLS client out of src/MiniClient.cpp
// into client_code.inc; fake_core.h stands in for the core.
#include <cassert>
#include <cstdio>
#include <initializer_list>

#include "MiniPowerBudget.h"
#include "fake_core.h"

namespace uspmini {
namespace {
constexpr uint32_t kHandshakeMs = 10000, kHttpMs = 6000;
#include "client_code.inc"

const std::string kLine = "HTTP/1.1 200 OK";

// One request as HTTPClient makes it: it copies the client and uses the copy.
struct Request {
  DeadlineState state;
  DeadlineClient own{state};
  std::unique_ptr<WiFiClient> client;
  uint32_t started = 0;

  explicit Request(uint32_t answerMs) {
    state.httpBudget = answerMs;
    client = own.clone();
    open();
  }
  void open() {
    state.start = started = millis();
    state.budget = kHandshakeMs;
    assert(client->connect("server", 443));
  }
  FailStep step() const { return state.step; }
  std::string line() { return client->readStringUntil('\n'); }
  uint32_t took() const { return millis() - started; }
};

// The limits of the weather, the alert map and the alert check.
constexpr uint32_t kLimits[] = {2000, 4000, 6000};

// A line that stops before its end, a missing answer and a line that comes
// too slowly all end with the time limit, not one more wait later.
void testLineEndsInTime() {
  for (uint32_t limit : kLimits) {
    const Server cases[] = {
        {"HTTP/1.1 2", limit - 1, 0},        // its first part comes very late
        {"HTTP/1.1 2", 100, 0},
        {kLine + "\r", limit - 1, 0},        // only the last byte is missing
        {"", 0, 0},
        {kLine + "\r\n", 0, limit / 10},
    };
    for (const Server& next : cases) {
      server = next;
      Request late(limit);
      late.line();
      assert(late.took() == limit);
      assert(late.own.expired() && !late.client->connected());
    }
  }
}

// A whole line in the last millisecond is still good.
void testLastMoment() {
  for (uint32_t limit : kLimits) {
    server = {kLine + "\n", limit - 1, 0};
    Request good(limit);
    assert(good.line() == kLine && good.took() == limit - 1);
  }
}

// The next connection of the same client waits for its answer again.
void testNextRequestWaits() {
  server = {"HTTP/1.1 2", 3000, 0};
  Request request(4000);
  request.line();
  assert(request.took() == 4000 && request.client->getTimeout() == 0);
  server = {kLine + "\n", 3000, 5};
  request.open();
  assert(request.client->getTimeout() == 4000);
  assert(request.line() == kLine && !request.own.expired());
}

// The other ways to read end the wait too.
void testOtherReads() {
  server = {"abc", 0, 0};
  uint8_t to[4];
  Request block(2000), look(2000);
  assert(look.client->peek() == 'a' && block.client->read(to, 4) == 3);
  assert(block.client->getTimeout() == 2000 && look.client->getTimeout() == 2000);
  clockMs += 2000;
  assert(look.client->peek() == -1 && block.client->read(to, 4) == -1);
  assert(block.client->getTimeout() == 0 && look.client->getTimeout() == 0);
}

// A connected request is at its answer; the core's calls of the panel move
// the step before that (hostByName and br_ssl_client_reset).
void testStep() {
  server = {kLine + "\n", 0, 0};
  DeadlineState fresh;
  assert(fresh.step == FailStep::Name);
  assert(Request(2000).step() == FailStep::Answer);
}

// The client without TLS, for the Hub at home: the same limits.
void testPlainClient() {
  for (const Server& next : {Server{"HTTP/1.1 2", 100, 0}, Server{"", 0, 0},
                             Server{kLine + "\n", 0, 200}}) {
    server = next;
    DeadlineState state;
    state.budget = 500;
    state.httpBudget = 1500;
    const PlainDeadlineClient own(state);
    const std::unique_ptr<WiFiClient> client = own.clone();
    const uint32_t started = millis();
    assert(client->connect("192.168.1.10", 8080) && client->getTimeout() == 1500);
    client->readStringUntil('\n');
    assert(millis() - started == 1500 && !client->connected() && own.expired());
  }
  server = {kLine + "\n", 100, 0};
  DeadlineState late;
  late.budget = 500;
  PlainDeadlineClient client(late);
  clockMs += 500;   // the time for the connection is over
  assert(!client.connect("192.168.1.10", 8080));
}

void runAll() {
  testPlainClient();
  testStep();
  testLineEndsInTime();
  testLastMoment();
  testNextRequestWaits();
  testOtherReads();
}
}  // namespace
}  // namespace uspmini

int main() {
  uspmini::runAll();
  clockMs = UINT32_MAX - 3000;   // millis() starts again from 0 meanwhile
  uspmini::runAll();
  std::puts("PASS: Ultra downloads: an incomplete answer ends in time");
}
