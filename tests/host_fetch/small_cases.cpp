// How the real fetch() of src/MiniClient.cpp counts the failures of a small
// JSON answer (MiniFailSteps.h), with the real reader of the body and the
// real JSON parser. test_fetch_small.py cuts the code out of the source; the
// connection is a stand-in.
#include "JsonText.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "MiniBlockReader.h"
#include "MiniFailSteps.h"
#include "MiniHttpBody.h"
#include "MiniHub.h"
#include "MiniLinkWatch.h"

#undef PSTR
#define PSTR(text) text

// The code under test asks for its memory with std::nothrow. Here such a
// request can be refused, and what is still in use is counted.
namespace {
int refuseAt = 0;   // the request that gets no memory, 1 for the next, 0: none
int inUse = 0;      // pieces of memory that were not given back
}  // namespace

void* operator new(size_t size) {
  void* const memory = std::malloc(size ? size : 1);
  if (!memory) std::abort();
  ++inUse;
  return memory;
}
void* operator new(size_t size, const std::nothrow_t&) noexcept {
  if (refuseAt && --refuseAt == 0) return nullptr;
  return operator new(size);
}
void* operator new[](size_t size, const std::nothrow_t& tag) noexcept {
  return operator new(size, tag);
}
void operator delete(void* memory) noexcept {
  if (memory) --inUse;
  std::free(memory);
}
void operator delete(void* memory, size_t) noexcept { operator delete(memory); }
void operator delete[](void* memory) noexcept { operator delete(memory); }

using namespace uspmini;

namespace {
constexpr int HTTP_CODE_NOT_MODIFIED = 304, kTlsTooLarge = 1;
constexpr size_t kBodyMax = 2048;
uint32_t clockMs = 0;
uint32_t millis() { return clockMs; }
void delay(uint32_t ms) { clockMs += ms; }
bool netConnected() { return true; }
bool clockSynced() { return true; }

// What the server answers.
struct Server {
  int status = 200;
  std::string body = "{}";
  int length = 2;         // Content-Length, -1: in chunks
  unsigned reads = 0;     // how often the panel read from the connection
} server;

struct TlsRoots {};
struct DeadlineState { uint32_t budget = 0, httpBudget = 0; FailStep step = FailStep::Answer; };
struct DeadlineClient {
  explicit DeadlineClient(DeadlineState&) {}
  bool expired() const { return false; }
  int lastTlsError() const { return 0; }
  bool connected() const { return at < server.body.size(); }
  int available() const { return int(server.body.size() - at); }
  int read(uint8_t* to, size_t size) {
    ++server.reads;
    size = std::min(size, server.body.size() - at);
    std::memcpy(to, server.body.data() + at, size);
    at += size;
    return int(size);
  }
  size_t at = 0;
};
struct BodyLink : DeadlineClient {   // here always the source itself
  BodyLink(DeadlineClient& client, const DeadlineState&, DeadlineClient*)
      : DeadlineClient(client) {}
};
struct Session { void clear() {} };
struct FetchRequest {
  const char* url = "alerts";
  bool alertPoll = true;
  uint16_t rx = 1024, handshakeMs = 1, httpMs = 1, maxAgeSec = 60;
  Session* session = nullptr;
  uint32_t hubAgeSec = 0;
};
struct FetchDiag {
  int status = 0, tls = 0, bodyResult = 0;
  uint16_t bodyBytes = 0, rx = 0;
  uint32_t elapsedMs = 0;
};
struct FetchReport { FetchDiag& diag; const char*& error; bool& tooLarge; };
struct FetchHttp {
  bool ageOk(uint16_t) const { return true; }
  void releaseFields() {}
  void end() {}
};
bool admitTls(const FetchRequest&, TlsRoots&, const char*&) { return true; }
bool setupClient(DeadlineClient&, const FetchRequest&, TlsRoots&) { return true; }
bool sendGet(FetchHttp&, DeadlineClient&, const FetchRequest&, const FetchReport& out) {
  out.diag.status = server.status;
  return server.status == 200;
}
bool checkHeaders(FetchHttp&, const FetchRequest&, size_t, int& expected, bool& chunked,
                  const char*&) {
  expected = server.length;
  chunked = server.length < 0;
  return true;
}
#include "small_reader.inc"
bool fetchFromHub(const FetchRequest&, BodySink&, const FetchReport&) { return false; }

LinkWatch g_linkWatch;
FailSteps g_failSteps;
#include "small_fetch.inc"

// Gives the JSON parser no memory.
struct NoMemory : ArduinoJson::Allocator {
  void* allocate(size_t) override { return nullptr; }
  void deallocate(void*) override {}
  void* reallocate(void*, size_t) override { return nullptr; }
} noMemory;

// Asks for one answer; the counts start from 0 each time.
bool ask(const Server& answer, JsonDocument& json) {
  server = answer;
  g_failSteps = FailSteps();
  FetchDiag diag;
  const char* error = "old";
  bool tooLarge = false;
  const bool ok = fetch(FetchRequest(), json, FetchReport{diag, error, tooLarge});
  assert(ok == !*error);
  return ok;
}

// The number of failures of all kinds that were counted.
unsigned counted() {
  unsigned sum = 0;
  for (uint8_t i = 0; i < kFailStepCount; ++i) sum += g_failSteps.of(FailStep(i));
  return sum;
}

// The answer is refused and counted once, at `step`.
void expectFailure(const Server& answer, FailStep step) {
  JsonDocument json;
  assert(!ask(answer, json));
  assert(counted() == 1 && g_failSteps.of(step) == 1);
}

void testAnswers() {
  JsonDocument json;
  assert(ask({200, "{\"a\":1}", 7}, json) && json["a"] == 1 && !counted());
  expectFailure({200, "{", 2}, FailStep::Answer);    // the end is missing
  expectFailure({200, "{", 1}, FailStep::Answer);    // whole, but broken JSON
  expectFailure({200, "1\r\n{\r\n0\r\n\r\n", -1}, FailStep::Answer);
  expectFailure({429}, FailStep::Refused);
}

// Without memory for the body (request 1) or for the block (request 2)
// nothing is read, and all memory is given back.
void testNoMemoryForBody() {
  for (int request : {1, 2}) {
    for (const Server& answer : {Server{}, Server{200, "2\r\n{}\r\n0\r\n\r\n", -1}}) {
      server = answer;   // its text takes memory only once
      const int before = inUse;
      refuseAt = request;
      expectFailure(answer, FailStep::PutOff);
      assert(!refuseAt && !server.reads && inUse == before);
    }
  }
}

void testNoMemoryForJson() {
  JsonDocument json(&noMemory);
  assert(!ask({200, "{\"a\":[1,2]}", 11}, json));
  assert(counted() == 1 && g_failSteps.of(FailStep::PutOff) == 1);
}
}  // namespace

int main() {
  testAnswers();
  testNoMemoryForBody();
  testNoMemoryForJson();
  std::puts("PASS: a failed small answer is counted once, at its step");
}
