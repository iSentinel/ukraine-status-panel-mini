// What the real fetchBody() and readAnswer() of src/MiniClient.cpp do with
// the answers of a server: one GET each time, and one note in the record of
// the connection (MiniLinkWatch.h). test_fetch_body.py cuts them out of the
// source; the connection itself is a stand-in.
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>

#include "MiniLinkWatch.h"

#define PSTR(text) text
#define USP_MINI_TARGETS 1
using namespace uspmini;

namespace {
constexpr int HTTP_CODE_NOT_MODIFIED = 304;
constexpr char kRegionalUrl[] = "list", kTargetsUrl[] = "targets", kAlertUrl[] = "alerts";
uint32_t g_now = 1000;
uint32_t millis() { return g_now; }
bool netConnected() { return true; }
bool clockSynced() { return true; }

// What the server answers.
struct Server {
  int status = 200;       // -1: no answer
  bool recent = true;     // the list behind a 304 is new enough
  bool expired = false;   // the time ran out
  unsigned gets = 0, bodies = 0, ends = 0;
} server;

struct TlsRoots {};
struct DeadlineState { uint32_t budget = 0, httpBudget = 0; };
struct DeadlineClient {
  explicit DeadlineClient(DeadlineState&) {}
  bool expired() const { return server.expired; }
};
struct BodySink { size_t limit() const { return 1000; } };
struct FetchRequest {
  const char* url;
  bool alertPoll;
  uint32_t handshakeMs = 1, httpMs = 1;
  uint16_t maxAgeSec = 60;
};
struct FetchDiag { int status = 0, tls = 0; uint16_t bodyBytes = 7; };
struct FetchReport { FetchDiag& diag; const char*& error; bool& tooLarge; };
struct FetchHttp {
  bool ageOk(uint16_t) const { return server.recent; }
  void releaseFields() {}
  void end() { ++server.ends; }
};
bool admitTls(const FetchRequest&, TlsRoots&, const char*&) { return true; }
void setupClient(DeadlineClient&, const FetchRequest&, TlsRoots&) {}
bool sendGet(FetchHttp&, DeadlineClient&, const FetchRequest&, const FetchReport& out) {
  ++server.gets;
  out.diag.status = server.status;
  return server.status > 0;
}
bool checkHeaders(FetchHttp&, const FetchRequest&, size_t, int&, bool&, const char*&) {
  return true;
}
bool readBody(BodySink&, DeadlineClient&, int, bool, const FetchReport& out) {
  ++server.bodies;
  out.diag.bodyBytes = 100;
  return !server.expired;
}

LinkWatch g_linkWatch;
#include "fetch_code.inc"

struct Result { bool ok; const char* error; uint16_t bytes; };
Result ask(const Server& answer, bool alertPoll = true) {
  server = answer;
  g_now += 10000;
  FetchDiag diag;
  const char* error = "old";
  bool tooLarge = false;
  BodySink sink;
  const FetchRequest rq{kAlertUrl, alertPoll};
  const bool ok = fetchBody(rq, sink, FetchReport{diag, error, tooLarge});
  assert(server.gets == 1);
  return {ok, error, diag.bodyBytes};
}

void testAnswers() {
  Result got = ask({200});
  assert(got.ok && server.bodies == 1 && server.ends == 1 && got.bytes == 100);
  got = ask({304});
  assert(got.ok && !*got.error && !server.bodies && server.ends == 1 && !got.bytes);
  got = ask({304, false});   // not changed, but too old to be trusted
  assert(!got.ok && *got.error && !server.bodies && !got.bytes);
  assert(!g_linkWatch.times());   // the server did answer each time
}

// No answer opens a bad time; every kind of answer after it closes it.
void testRecord() {
  const Server lost{-1}, cut{200, true, true};
  unsigned misses = 0;
  for (const Server& failed : {lost, cut})
    for (const Server& answer : {Server{200}, Server{304}, Server{304, false}}) {
      assert(!ask(failed).ok);
      assert(g_linkWatch.last().checks == ++misses && !g_linkWatch.last().ms);
      ask(answer);
      assert(g_linkWatch.last().checks == misses && g_linkWatch.last().ms);
    }
  assert(!ask(lost, false).ok && g_linkWatch.last().internet == 1);
  assert(g_linkWatch.times() == 1);
}
}  // namespace

int main() {
  testAnswers();
  testRecord();
  std::puts("PASS: one GET and one note for each answer: 200, 304, too old, none, cut off");
}
