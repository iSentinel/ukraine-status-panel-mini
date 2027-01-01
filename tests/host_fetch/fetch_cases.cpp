// What the real fetchBody() and readAnswer() of src/MiniClient.cpp do with
// the answers of a server: one GET each time, and one note in the record of
// the connection (MiniLinkWatch.h) and one count of a failure at its step
// (MiniFailSteps.h). test_fetch_body.py cuts them out of the
// source; the connection itself is a stand-in.
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>

#include "MiniFailSteps.h"
#include "MiniLinkWatch.h"

#define PSTR(text) text
#define FPSTR(text) text
#define F(text) text
#define FW_VERSION "1"
#define USP_DIAG_REPORT_FILE "report"
#define USP_MINI_TARGETS 1
using namespace uspmini;

namespace {
constexpr int HTTP_CODE_NOT_MODIFIED = 304;
constexpr char kRegionalUrl[] = "list", kTargetsUrl[] = "targets", kAlertUrl[] = "alerts";
uint32_t g_now = 1000;
uint32_t millis() { return g_now; }
bool g_online = true, g_clock = true, g_memory = true;
bool netConnected() { return g_online; }
bool clockSynced() { return g_clock; }

// What the server answers.
struct Server {
  int status = 200;       // -1: no answer
  bool recent = true;     // the list behind a 304 is new enough
  bool expired = false;   // the time ran out
  FailStep step = FailStep::Answer;   // how far the request came
  int tls = 0;            // the TLS error
  unsigned gets = 0, bodies = 0, ends = 0;
} server;

struct TlsRoots {};
struct DeadlineState { uint32_t budget = 0, httpBudget = 0; FailStep step = server.step; };
struct DeadlineClient {
  explicit DeadlineClient(DeadlineState&) {}
  bool expired() const { return server.expired; }
  int lastTlsError() const { return server.tls; }
};
struct BodySink {
  size_t limit() const { return 1000; }
  bool outOfMemory() const { return false; }
};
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
bool admitTls(const FetchRequest&, TlsRoots&, const char*&) { return g_memory; }
bool ciphersFit = true;   // false: no memory for the list of ciphers
bool setupClient(DeadlineClient&, const FetchRequest&, TlsRoots&) { return ciphersFit; }
bool sendGet(FetchHttp&, DeadlineClient&, const FetchRequest&, const FetchReport& out) {
  ++server.gets;
  out.diag.status = server.status;
  out.diag.tls = server.tls;
  return server.status == 200 || server.status == 304;
}
bool checkHeaders(FetchHttp&, const FetchRequest&, size_t, int&, bool&, const char*&) {
  return true;
}
bool readBody(BodySink&, DeadlineClient&, int, bool, const FetchReport& out) {
  ++server.bodies;
  out.diag.bodyBytes = 100;
  return !server.expired;
}

// What the reports of the diagnostic firmware use.
using String = std::string;
constexpr int kTlsTooLarge = 6;
unsigned g_begins = 0, g_posts = 0;
struct File {
  explicit operator bool() const { return true; }
  size_t size() const { return 5; }
};
struct { File open(const char*, const char*) { return {}; } } LittleFS;
struct HTTPClient {
  void setTimeout(uint32_t) {}
  void setReuse(bool) {}
  void setUserAgent(const char*) {}
  bool begin(DeadlineClient&, const String&) { return ++g_begins; }
  void addHeader(const char*, const String&) {}
  int sendRequest(const char*, File*, size_t) { ++g_posts; return server.status; }
  int sendRequest(const char*, const uint8_t*, size_t) { ++g_posts; return server.status; }
  void end() {}
};
struct MiniDiag {
  enum class Job : uint8_t { None, Report, Forget };
  struct State { uint8_t id[16], key[16]; };
  State state() const { return {}; }
} miniDiag;
void diagHex(const uint8_t*, char* text) { *text = 0; }

LinkWatch g_linkWatch;
FailSteps g_failSteps;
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
  assert(server.gets == (g_online && g_clock && g_memory && ciphersFit ? 1u : 0u));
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

// Every failed request is counted once, at the step where it ended.
void testFailSteps() {
  auto expect = [](const Server& answer, FailStep step) {
    g_failSteps = FailSteps();
    assert(!ask(answer).ok);
    for (uint8_t i = 0; i < kFailStepCount; ++i)
      assert(g_failSteps.of(FailStep(i)) == (FailStep(i) == step ? 1 : 0));
  };
  const Server broken{200, true, true};
  expect({-1, true, false, FailStep::Name}, FailStep::Name);
  expect({-1, true, true, FailStep::Name}, FailStep::Name);
  expect({-1, true, false, FailStep::Connection}, FailStep::Connection);
  expect({-1, true, false, FailStep::Tls, 62}, FailStep::Tls);
  expect({-1, true, false, FailStep::Connection, kTlsNoMemory}, FailStep::PutOff);
  expect({-11, true, true}, FailStep::Answer);
  expect(broken, FailStep::Answer);
  expect({304, false}, FailStep::Answer);   // too old
  expect({429}, FailStep::Refused);
  expect({503}, FailStep::Refused);
  expect({0}, FailStep::PutOff);            // no memory for the request itself
  g_memory = false;
  expect({200}, FailStep::PutOff);
  g_memory = true;
  ciphersFit = false;
  expect({200}, FailStep::PutOff);
  ciphersFit = true;
  g_clock = false;
  expect({200}, FailStep::PutOff);
  g_online = false;
  expect({200}, FailStep::Wifi);
  g_clock = g_online = true;
  // A good answer counts nothing and clears nothing.
  assert(!ask({429}).ok && ask({200}).ok && ask({304}).ok);
  assert(g_failSteps.of(FailStep::Refused) == 1);
}

// A report and a request to delete the data: one POST, or none at all and
// the status 0 when there is no memory for the list of ciphers.
void testDiagnosticReports() {
  server = Server{204};
  for (const auto job : {MiniDiag::Job::Report, MiniDiag::Job::Forget})
    for (const bool fits : {true, false}) {
      ciphersFit = fits;
      g_begins = g_posts = 0;
      FetchDiag diag;
      const char* error = "";
      bool tooLarge = false;
      sendDiag({kAlertUrl, false}, job, FetchReport{diag, error, tooLarge});
      assert(g_begins == fits && g_posts == fits);
      assert(diag.status == (fits ? 204 : 0) && !*error == fits && !tooLarge);
    }
  ciphersFit = true;
}
}  // namespace

int main() {
  testAnswers();
  testRecord();
  testFailSteps();
  testDiagnosticReports();
  std::puts("PASS: one GET and one note for each answer: 200, 304, too old, none, cut off");
}
