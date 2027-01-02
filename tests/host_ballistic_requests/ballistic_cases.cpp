// Host test of the requests for the report of alerts.in.ua during an alert
// in Kyiv. tests/test_ballistic_requests.py cuts the real functions out of
// src/MiniClient.cpp and builds them together with the stand-ins below,
// which give the next answer of the server.
#define USP_MINI_TARGETS 1
#define USP_STEP
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <string>

#include <ArduinoJson.h>

#include "MiniData.h"
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniSirenAlerts.h"
#include "MiniTrustDer.h"   // the real numbers of the certificate lists
#define private public   // the test starts single requests
#include "MiniClient.h"
#undef private

namespace uspmini {
namespace {
const char kAlertUrl[] = "kyiv", kBallisticUrl[] = "report";
constexpr int HTTP_CODE_NOT_MODIFIED = 304;
constexpr uint16_t kTargetsRx = 4096;
constexpr uint32_t kTargetsWorstMs = 7500, kTargetsMinBlock = 12288;
constexpr uint32_t kBallisticConnectMs = 4500, kBallisticHttpMs = 2500;
constexpr uint32_t kBallisticMaxAgeSec = 60;

struct SessionCache {
  unsigned cleared = 0;
  void clear() { ++cleared; }
  const SessionCache* get() const { return this; }
} alertSession, neptunSession;
LinkWatch g_linkWatch;
uint32_t freeBlock = 20000;
uint32_t platformMaxFreeBlock() { return freeBlock; }

struct FetchRequest {
  const char* url;
  TrustRef trust;
  uint16_t rx;
  SessionCache* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  uint32_t maxAgeSec = 15;
  const char* range = nullptr;
  bool alertPoll = false;
  char* tag = nullptr;
  bool dated = false;
  bool rsaOnly = false;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};

// What the server says next.
struct Answer {
  int status = 200;
  std::string body;
  std::string changed = "Mon, 28 Dec 2026 19:39:04 GMT";   // "Last-Modified"
  const char* error = "";   // the reason when the request fails
};
Answer kyivAnswer, reportAnswer;
std::string sentMark;       // the time that the last request for the report named
unsigned reports = 0;       // requests for the report so far

// Text of one header, with the names that the panel's String has.
struct Header : std::string {
  using std::string::string;
  Header(const std::string& text) : std::string(text) {}
  bool isEmpty() const { return empty(); }
  bool equalsIgnoreCase(const char* other) const { return *this == other; }
};
struct FetchHttp {
  Header mark;
  int getSize() const { return -1; }
  bool ageOk(uint32_t) const { return true; }
  Header transfer() const { return "chunked"; }
  Header encoding() const { return ""; }
  Header etag() const { return mark; }
};
// The TLS client: it only notes which ciphers it was told to offer.
constexpr uint16_t kCiphers[] = {0xCCA9, 0xCCA8, 0xC02F};
constexpr uint16_t kRsaCiphers[] = {0xCCA8, 0xC02F};
struct TlsRoots {
  int list() const { return 0; }
};
struct DeadlineClient {
  int ciphers = 0;   // how many it offers
  const SessionCache* session = nullptr;   // the saved session it offers
  void setTrustAnchors(int) {}
  void setSession(const SessionCache* saved) { session = saved; }
  void setX509Time(time_t) {}
  void setBufferSizes(int, int) {}
  void setTimeout(uint32_t) {}
  bool setCiphers(const uint16_t* list, int count) {
    assert(list == (count == 2 ? kRsaCiphers : kCiphers));
    ciphers = count;
    return true;
  }
};
const char* partError(FetchHttp&, const FetchRequest&, int) { return ""; }
// These parts are built as for the ESP8266.
#define ARDUINO_ARCH_ESP8266 1
#include "request_code.inc"
#undef ARDUINO_ARCH_ESP8266

// Gives the report to the scan, as the class of the same name in the panel.
template <class Scan> struct ScanSink {
  ScanSink(Scan& scan, const char*) : scan_(scan) {}
  void read(const std::string& body) {
    for (const char c : body)
      if (!scan_.done()) scan_.feed(c);
  }
  Scan& scan_;
};
template <class Sink> bool fetchBody(const FetchRequest& rq, Sink& sink, const FetchReport& out) {
  ++reports;
  assert(!rq.alertPoll && rq.dated);
  // The P-384 certificate of this server is too slow for the chip (#457).
  DeadlineClient client;
  TlsRoots roots;
  assert(setupClient(client, rq, roots));
  assert(rq.trust == kGoogleRsaRoot && client.ciphers == 2 && !client.session);
  sentMark = rq.tag;
  out.diag.status = reportAnswer.status;
  out.error = reportAnswer.error;
  if (reportAnswer.status != 200) return textEmpty(out.error);
  FetchHttp http{reportAnswer.changed};
  int expected = 0;
  bool chunked = false;
  if (!checkHeaders(http, rq, 98304, expected, chunked, out.error)) return false;
  sink.read(reportAnswer.body);
  out.error = reportAnswer.error;
  return textEmpty(out.error);
}
bool fetch(const FetchRequest&, JsonDocument& doc, const FetchReport& out) {
  out.diag.status = kyivAnswer.status;
  out.error = kyivAnswer.error;
  return textEmpty(out.error) && !deserializeJson(doc, kyivAnswer.body);
}
}  // namespace

// Parts of the panel that this test does not look at.
TrustRef MiniClient::alertRoots(AlertServer) const { return kAlertRoots; }
RegionalDisplay MiniClient::regionalDisplay() const { return RegionalDisplay::Unknown; }
bool MiniClient::targetsRecent() const { return false; }
void MiniClient::forgetTargets() {}
void MiniClient::finishAlert(int, bool) {
  alertAt_ = millis();
  alertDelay_ = 10000;
}

#define ARDUINO_ARCH_ESP8266 1
#include "client_code.inc"
#undef ARDUINO_ARCH_ESP8266

namespace {
const std::string kHead = "(Europe/Kyiv, 2026-12-28T21:34:10+02:00)\n\n## 4. THREAT ACTIVITY\n\n";
const std::string kLine = "- **21:22 — ballistic missiles** over m. Kyiv (м. Київ) — text\n";
const std::string kEnd = "\n## 5. INCIDENT REPORTS\n";

/** One check of Kyiv Digital with the given causes; "" for the all-clear. */
void check(MiniClient& client, const std::string& causes, int number = 3137,
           const std::string& since = "2026-12-28 21:23:47") {
  kyivAnswer.body = "{\"current\":{\"state\":" + std::string(causes.empty() ? "0" : "1") +
      ",\"causes\":[" + causes + "],\"created_at\":\"" + since +
      "\"},\"stats\":{\"total_alerts\":" + std::to_string(number) + "}}";
  client.serviceKyivAlert();
}
/** Ask for the report as service() does: only when it is due. */
bool ask(MiniClient& client, const Answer& next) {
  client.ballistic_.pauseSec_ = 0;   // the pause is over (test_ballistic_report.cpp)
  const uint32_t now = client.alertAt_ + 2000;
  if (!client.ballisticDue(now)) return false;
  reportAnswer = next;
  client.serviceBallistic();
  return true;
}
const Answer kNothing{200, kHead + kEnd};
const Answer kBallistic{200, kHead + kLine + kEnd};

void testAddedUntilTheEnd() {
  MiniClient client;
  check(client, "");
  assert(!ask(client, kBallistic));   // no alert: nothing is asked for
  check(client, "\"missile\"");
  assert(ask(client, kNothing) && client.threats() == Missile);
  assert(textEmpty(client.ballistic().error()));
  assert(ask(client, kBallistic) && client.threats() == (Missile | Ballistic));
  assert(threatColor(client.threats()) == ThreatColor::Ballistic);
  check(client, "\"missile\"");
  assert(client.threats() == (Missile | Ballistic) && !ask(client, kNothing));
  check(client, "");
  assert(!client.threats());
  check(client, "\"drone\"");         // the next alert starts afresh
  assert(client.threats() == Drone && ask(client, kNothing) && sentMark.empty());
}

/** A request to NEPTUN, such as the alert map: its own session, all ciphers. */
void checkMapRequest() {
  const FetchRequest rq{"map", kAlertRoots, kTargetsRx, &neptunSession};
  DeadlineClient client;
  TlsRoots roots;
  assert(setupClient(client, rq, roots));
  assert(client.session == &neptunSession && client.ciphers == 3);
}
// The saved session of NEPTUN is never offered to alerts.in.ua (see
// fetchBody() above), and no report, good or failed, changes it.
void testSessionsApart() {
  MiniClient client;
  const unsigned cleared = neptunSession.cleared + alertSession.cleared;
  check(client, "\"missile\"");
  checkMapRequest();
  assert(ask(client, kNothing));
  checkMapRequest();
  assert(ask(client, Answer{-1, "", "", "request deadline"}));
  checkMapRequest();
  assert(neptunSession.cleared + alertSession.cleared == cleared);
}

// Kyiv Digital could not be reached for hours, and the all-clear was missed.
void testAfterSilence() {
  const Answer kLater{200, "(Europe/Kyiv, 2026-12-29T09:35:10+02:00)\n\n"
                           "## 4. THREAT ACTIVITY\n\n- **09:31 — ballistic missiles** over "
                           "m. Kyiv (м. Київ) — text\n" + kEnd};
  for (const bool another : {false, true}) {
    MiniClient client;
    check(client, "\"missile\"");
    assert(ask(client, kBallistic));
    kyivAnswer.error = "HTTP transport";
    client.serviceKyivAlert();
    kyivAnswer.error = "";
    assert(client.threats() == (Missile | Ballistic));
    if (!another) {   // the same long alert, now with one more cause
      check(client, "\"missile\",\"drone\"");
      assert(client.threats() == (Missile | Drone | Ballistic) && !ask(client, kNothing));
      continue;
    }
    check(client, "\"missile\"", 3138, "2026-12-29 09:30:00");
    assert(client.threats() == Missile);
    assert(ask(client, kBallistic) && sentMark.empty());   // the report of the day before
    assert(client.threats() == Missile);
    assert(ask(client, kLater) && client.threats() == (Missile | Ballistic));
  }
}

void testWhenItIsAsked() {
  MiniClient client;
  check(client, "\"ballistic\"");
  assert(!ask(client, kBallistic));   // Kyiv Digital has said it already
  check(client, "\"missile\"");
  const uint32_t at = client.alertAt_;
  assert(client.ballisticDue(at + 2500) && !client.ballisticDue(at + 2501));
  assert(!client.ballisticDue(at + 10000));   // the alert check comes first
  freeBlock = kTargetsMinBlock - 1;
  assert(!client.ballisticDue(at));
  freeBlock = 20000;
  client.alertsEnabled_ = false;
  assert(!client.ballisticDue(at));
  client.alertsEnabled_ = true;
  assert(ask(client, kBallistic));
  client.setAlertRegion(22);          // another place: the mark is forgotten
  assert(!client.ballistic().found() && !ask(client, kBallistic));
}

void testFailuresChangeNothing() {
  MiniClient client;
  check(client, "\"missile\"");
  const uint32_t at = client.alertAt_, delay = client.alertDelay_;
  const unsigned before = alertSession.cleared;
  const Answer kLost{-1, "", "", "HTTP transport"}, kRefused{429, "", "", "rate limited"};
  const Answer kCut{200, kHead, "", "report incomplete"}, kOtherForm{200, "# NEWS\n"};
  for (const Answer& next : {kLost, kRefused, kCut, kOtherForm}) {
    assert(ask(client, kNothing) && client.ballistic_.mark()[0]);
    assert(ask(client, next) && client.threats() == Missile);
    assert(!textEmpty(client.ballistic().error()) && !client.ballistic_.mark()[0]);
  }
  assert(client.alertAt_ == at && client.alertDelay_ == delay);
  assert(alertSession.cleared == before && textEmpty(client.alertError_));
  assert(ask(client, kBallistic) && client.threats() == (Missile | Ballistic));
}

void testUnchangedReport() {
  MiniClient client;
  check(client, "\"missile\"");
  assert(ask(client, kNothing) && sentMark.empty());
  assert(ask(client, Answer{304}) && sentMark == kNothing.changed);
  assert(textEmpty(client.ballistic().error()) && client.threats() == Missile);
  assert(ask(client, kNothing) && sentMark == kNothing.changed);   // still kept
  // A time that is too long for its place is left out, not cut.
  assert(ask(client, Answer{200, kHead + kEnd, std::string(kDateMarkSize, 'x')}));
  assert(!client.ballistic_.mark()[0]);
}
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testAddedUntilTheEnd();
  testSessionsApart();
  testAfterSilence();
  testWhenItIsAsked();
  testFailuresChangeNothing();
  testUnchangedReport();
  std::puts("PASS: report of alerts.in.ua: only during an alert in Kyiv and between its checks, "
            "ballistic missiles stay until the alert ends, failures change nothing");
}
