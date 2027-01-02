// Tries the reports of the diagnostic firmware as the panel makes them
// (src/MiniDiag.cpp) on a computer: made-up alert checks every 15 seconds,
// files in memory and answers of a made-up server. No private setting may
// get into a report, and no alert check may wait for one.
//
// Build and run from the repository folder (ArduinoJson 7.4.3 in $AJ):
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings -I $AJ tests/test_diag_service.cpp -o /tmp/test_diag_service
//   /tmp/test_diag_service
//
// Every check prints PASS or FAIL; the program ends with 1 when any check
// failed.
#define USP_MINI_DIAG_REPORTS 1
#include <ArduinoJson.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <new>
#include "MiniDiag.cpp"

using namespace uspmini;

HostFs LittleFS;
HostEsp ESP;
HostSerial Serial;
HostWiFi WiFi;

namespace {
constexpr uint32_t kAlertEvery = 15000;   // time between two alert checks
constexpr uint32_t kMin = 60000;
constexpr uint32_t kEpoch = 1798106400;   // 24.12.2026 12:00 in Kyiv
const char* const kReport = "/diag-report.json";
const char* const kState = "/diag-state.bin";
const char* const kHours = "/diag-hours.bin";

uint32_t alertDue = 0;       // millis() of the next alert check
uint32_t alertLate = 0;      // the longest an alert check had to wait
bool synced = true, mounted = true;
RestartWhy why = RestartWhy::Update;
WifiLosses losses;
bool crashKept = false;
int failures = 0;

void expect(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}
}  // namespace

// The parts of the panel that the reports ask.
bool settingsMounted() { return mounted; }
bool clockSynced() { return synced; }
const char* buildCommit() { return "f6ddc6a4aa"; }
RestartWhy appRestartWhy() { return why; }
WifiLosses netWifiLosses() { return losses; }
uint32_t netLongestLossMs() { return 42000; }
int netRSSI() { return -61; }
unsigned netLogCount() { return 1; }
void netLogText(unsigned, char* out, unsigned size) { snprintf(out, size, "b1 +2s join 0"); }
void platformLows(uint32_t& heap, uint32_t& block) { heap = 9200; block = 8000; }
bool platformCrashRecordGet(PlatformCrashRecord& out) {
  out = PlatformCrashRecord{};
  out.code = CRASH_RST_EXCEPTION;
  return crashKept;
}
namespace keepalive { uint32_t skipped() { return 1; } }
namespace txorder {
uint32_t reordered() { return 2; }
uint32_t lostEnds() { return 3; }
}  // namespace txorder
extern "C" time_t time(time_t* out) noexcept {
  static uint32_t past = 0;   // the clock goes on over a start of the panel
  static unsigned long seen = 0;
  if (hostMillis < seen) past += seen / 1000;
  seen = hostMillis;
  const time_t now = time_t(kEpoch + past + hostMillis / 1000);
  if (out) *out = now;
  return now;
}
namespace uspmini {
MiniClient miniClient;
ShellyView MiniClient::shellyView() const { return ShellyView::Off; }
bool MiniClient::lanStepFits(uint32_t worstMs) const { return hostMillis + worstMs <= alertDue; }
const FailSteps& MiniClient::failSteps() { static FailSteps none; return none; }
}  // namespace uspmini

namespace {
Settings settings;

/** The main loop for `ms`: alert checks on time, the reports in between. */
void run(uint32_t ms) {
  const uint32_t end = hostMillis + ms;
  while (int32_t(end - hostMillis) > 0) {
    if (int32_t(hostMillis - alertDue) >= 0) {
      if (hostMillis - alertDue > alertLate) alertLate = hostMillis - alertDue;
      alertDue = hostMillis + kAlertEvery;
    }
    miniDiag.service(settings);
    hostMillis += 20;
  }
}

/** The panel starts (again); the files stay. */
void start(bool crashed = false) {
  time(nullptr);
  hostMillis = alertDue = 0;
  time(nullptr);
  miniDiag.~MiniDiag();
  new (&miniDiag) MiniDiag;
  miniDiag.begin(crashed);
}

JsonDocument report() {
  JsonDocument doc;
  deserializeJson(doc, LittleFS.files[kReport]);
  return doc;
}

/** The server answers what waits now with `status`. */
MiniDiag::Job answer(int status) {
  const MiniDiag::Job job = miniDiag.job(hostMillis);
  if (job != MiniDiag::Job::None) miniDiag.finished(job, status, hostMillis);
  return job;
}

void firstReport() {
  start();
  const std::string state = LittleFS.files[kState];
  run(3 * kMin - 100);
  expect("nothing to send in the first 3 minutes",
         miniDiag.job(hostMillis) == MiniDiag::Job::None && !LittleFS.files.count(kReport));
  run(20000);
  JsonDocument doc = report();
  expect("the first report is ready", miniDiag.job(hostMillis) == MiniDiag::Job::Report && doc["n"] == 1);
  expect("start 1, not after a crash", doc["boot"] == 1 && doc["starts"] == 1 && doc["crashes"] == 0);
  char key[33];
  diagHex(miniDiag.state().key, key);
  expect("the key is not in the report", LittleFS.files[kReport].find(key) == std::string::npos);
  expect("and the state is in flash before it", LittleFS.files[kState] != state);
}

void sameUntilTaken() {
  const std::string first = LittleFS.files[kReport];
  answer(-1);
  run(14 * kMin);
  expect("no answer: a pause", miniDiag.job(hostMillis) == MiniDiag::Job::None);
  run(2 * kMin);
  expect("then the same report again", miniDiag.job(hostMillis) == MiniDiag::Job::Report &&
                                             LittleFS.files[kReport] == first);
  start();
  run(3 * kMin + 1000);
  expect("the same report also after a start", miniDiag.job(hostMillis) == MiniDiag::Job::Report &&
                                                   LittleFS.files[kReport] == first);
  answer(204);
  expect("taken", miniDiag.takenAgoSec(hostMillis) == 0 && !miniDiag.state().waiting);
  run(20000);
  JsonDocument doc = report();
  expect("the next one counts the start in between",
         doc["boot"] == 2 && doc["n"] == 1 && doc["starts"] == 1);
  run(2 * kMin);
  answer(204);
  run(14 * kMin);
  answer(204);
  run(kMin);
  doc = report();
  expect("a report every 15 minutes, no start since the last one",
         doc["n"] == 2 && doc["starts"] == 0 && doc["sec"] >= 899 && doc["sec"] <= 930);
}

void crash() {
  answer(204);
  why = RestartWhy::AfterCrash;
  crashKept = true;
  start(true);    // the start right after the crash
  start(false);   // and the usual one after it
  run(4 * kMin);
  JsonDocument doc = report();
  expect("a crash and both starts", doc["starts"] == 2 && doc["crashes"] == 1 &&
                                        doc["crash"]["reason"] == int(CRASH_RST_EXCEPTION));
  answer(204);
  run(16 * kMin);
  expect("an old crash is not told again", report()["crash"].isNull() && report()["crashes"] == 0);
}

void crashWhileSending() {
  run(16 * kMin);
  start(true);   // the report was made, but no request with it has ended
  run(59 * kMin);
  expect("after a crash while sending: no request for an hour",
         miniDiag.state().waiting && miniDiag.job(hostMillis) == MiniDiag::Job::None);
  run(2 * kMin);
  expect("then one", answer(-1) == MiniDiag::Job::Report);
  start();
  run(4 * kMin);
  expect("a request that only failed holds nothing back", answer(204) == MiniDiag::Job::Report);
  run(2 * kMin);
}

void noMemoryToSend() {
  run(16 * kMin);
  answer(-1);
  run(16 * kMin);
  answer(204);
  run(16 * kMin);
  expect("a request that was not sent", answer(0) == MiniDiag::Job::Report);
  run(4 * kMin);
  expect("not at once again", miniDiag.job(hostMillis) == MiniDiag::Job::None);
  run(2 * kMin);
  expect("but after 5 minutes", answer(0) == MiniDiag::Job::Report);
  run(6 * kMin);
  expect("and the pause does not grow", miniDiag.job(hostMillis) == MiniDiag::Job::Report);
  start(true);
  run(59 * kMin);
  expect("the first real request is still to come: an hour after a crash",
         miniDiag.job(hostMillis) == MiniDiag::Job::None);
  run(2 * kMin);
  expect("then it is sent", answer(204) == MiniDiag::Job::Report);
}

void offline() {
  answer(204);
  run(16 * kMin);
  for (int i = 0; i < 60 * 60; ++i) {   // 60 hours without the server
    run(kMin);
    answer(-1);
  }
  expect("the hours are kept, but not more than 48",
         LittleFS.files[kHours].size() == kDiagHours * sizeof(DiagHour));
  run(61 * kMin);
  answer(204);
  run(2 * kMin);
  JsonDocument doc = report();
  expect("the next report tells about them", doc["offline"].size() > 20 && doc["offline"][0][1] == 9200);
  expect("and counts all the time since the last one", doc["sec"] > 60 * 3600);
  expect("once", !LittleFS.files.count(kHours));
  expect("no alert check waited", alertLate <= 20);
}

void refused() {
  run(2 * kMin);
  answer(400);
  expect("a report that the server refuses is dropped", !miniDiag.state().waiting);
  run(16 * kMin);
  expect("and the next one is made", miniDiag.state().waiting);
}

void forget() {
  const std::string old = report()["id"];
  miniDiag.askForget();
  expect("the owner asks to delete the data", miniDiag.forgetting() && answer(503) == MiniDiag::Job::Forget);
  run(16 * kMin);
  expect("no answer: asked again, no new report", answer(204) == MiniDiag::Job::Forget && !miniDiag.forgetting());
  expect("the old report is gone", !LittleFS.files.count(kReport) && !miniDiag.state().waiting);
  run(14 * kMin);
  expect("a new report not at once", !LittleFS.files.count(kReport));
  run(2 * kMin);
  expect("and under a new number", LittleFS.files.count(kReport) && report()["id"] != old && report()["boot"] == 1);
  expect("the first one, about the time after the deletion only",
         report()["n"] == 1 && report()["sec"].as<uint32_t>() <= 16 * 60);
}

/** The data is deleted a minute before the end of an hour without the server.
 *  What happened in this hour belongs to the old number. */
void forgetInTheHour() {
  answer(204);   // an hour begins
  run(59 * kMin);
  losses.ended += 5;
  miniDiag.askForget();
  expect("deleted just before the hour ends", answer(204) == MiniDiag::Job::Forget && !miniDiag.forgetting());
  run(16 * kMin);
  expect("the new number tells nothing about that hour",
         miniDiag.state().waiting && report()["n"] == 1 && !report()["offline"].is<JsonArray>());
  ++losses.ended;
  run(45 * kMin);
  answer(204);
  run(16 * kMin);
  const JsonDocument doc = report();
  expect("the next hour has its own loss only, and no start",
         doc["n"] == 2 && doc["offline"].size() == 1 && doc["offline"][0][2] == 1 && doc["offline"][0][3] == 0);
}

void troubles() {
  answer(204);
  synced = false;
  const std::string before = LittleFS.files[kReport];
  run(20 * kMin);
  expect("without the right time no report is made", LittleFS.files[kReport] == before);
  synced = true;
  LittleFS.writeLimit = 40;   // the flash is full
  run(2 * kMin);
  expect("a full flash: no report, and the panel goes on", !miniDiag.state().waiting);
  LittleFS.writeLimit = SIZE_MAX;
  ESP.maxFreeBlock = 3000;
  run(2 * kMin);
  expect("no memory: later", !miniDiag.state().waiting);
  ESP.maxFreeBlock = 30000;
  run(2 * kMin);
  expect("both are over: a report", miniDiag.state().waiting);
  mounted = false;
  start();
  run(5 * kMin);
  expect("rescue mode: no files, no reports", miniDiag.job(hostMillis) == MiniDiag::Job::None);
  mounted = true;
  LittleFS.files[kState] = "damaged";
  start();
  expect("a damaged file: a new number", miniDiag.state().boot == 1);
  miniDiag.clear();
  run(20 * kMin);
  expect("a factory reset leaves no file", LittleFS.files.empty());
}

/** Time passes at once, without the main loop. */
void skip(uint32_t ms) {
  hostMillis += ms;
  alertDue = hostMillis + kAlertEvery;
}

void healFlash() {
  LittleFS.opensLeft = LittleFS.removesLeft = LittleFS.writeLimit = SIZE_MAX;
  LittleFS.commits = true;
}

void tooOld() {
  constexpr uint32_t kDay = 86400000;
  LittleFS.files.clear();
  start();
  run(4 * kMin);
  answer(-1);
  skip(19 * kDay);
  expect("a report of 19 days is still sent", miniDiag.job(hostMillis) == MiniDiag::Job::Report);
  skip(12 * kDay);
  expect("one of 31 days is not, also when the server would take it",
         answer(204) == MiniDiag::Job::None && miniDiag.takenAgoSec(hostMillis) < 0);
  start();
  synced = false;
  run(62 * kMin);
  expect("after a start nothing is sent before the time is known", answer(204) == MiniDiag::Job::None);
  synced = true;
  expect("and then not the old one", answer(204) == MiniDiag::Job::None);
  run(20000);
  LittleFS.files.erase(kHours);
  run(2 * kMin);
  expect("a new report takes its place", report()["boot"] == 2 && answer(204) == MiniDiag::Job::Report);
}

/** The server as the collector does it: it knows a report by its number and
 *  ignores a repeat. */
struct Server {
  std::map<std::string, std::string> reports;   // number of the report -> its text
  std::string forgotten;                        // panel whose data was deleted
  bool twoTexts = false, cameBack = false;
  int starts = 0, crashes = 0;

  void take() {
    const MiniDiag::Job job = miniDiag.job(hostMillis);
    if (job == MiniDiag::Job::None) return;
    char id[33];
    diagHex(miniDiag.state().id, id);
    if (job == MiniDiag::Job::Forget) {
      forgotten = id;
    } else {
      JsonDocument doc = report();
      if (forgotten == doc["id"].as<std::string>() || forgotten == id) cameBack = true;
      const std::string number = doc["id"].as<std::string>() + "/" + doc["boot"].as<std::string>() + "/" +
                                 doc["n"].as<std::string>();
      const auto added = reports.emplace(number, LittleFS.files[kReport]);
      if (added.second) {
        starts += doc["starts"].as<int>();
        crashes += doc["crashes"].as<int>();
      } else if (added.first->second != LittleFS.files[kReport]) {
        twoTexts = true;
      }
    }
    miniDiag.finished(job, 204, hostMillis);
  }
};

/** The flash stops working after `step` files in one of three ways. */
void breakFlash(int way, size_t step) {
  if (way == 0) LittleFS.opensLeft = step;
  if (way == 1) LittleFS.removesLeft = step;
  if (way == 2) LittleFS.commits = false;
}

/** Both a report and a deletion, with the flash failing at every step of
 *  them. Then it works again, with or without a loss of the power. */
void brokenFlash(bool powerLost, bool forget) {
  bool counted = true, once = true, gone = true, goesOn = true;
  for (int way = 0; way < 3; ++way) {
    for (size_t step = 0; step < 14; ++step) {
      LittleFS.files.clear();
      Server server;
      start(true);
      run(4 * kMin);
      server.take();              // the first report: one start, one crash
      start(true);
      run(2 * kMin);
      if (forget) miniDiag.askForget();
      breakFlash(way, step);
      run(2 * kMin);
      server.take();
      run(2 * kMin);
      server.take();
      healFlash();
      if (powerLost) start(true);
      for (int i = 0; i < 10; ++i) {
        run(16 * kMin);
        server.take();
      }
      const int starts = powerLost ? 3 : 2;
      once = once && !server.twoTexts;
      goesOn = goesOn && server.reports.size() > 3;
      if (forget) gone = gone && !server.forgotten.empty() && !server.cameBack;
      else counted = counted && server.starts == starts && server.crashes == starts;
    }
  }
  const std::string name = std::string(forget ? "deletion" : "report") + (powerLost ? ", power lost: " : ": ");
  const auto tell = [&name](const char* what, bool ok) { expect((name + what).c_str(), ok); };
  if (forget) tell("nothing comes under the deleted number", gone);
  else tell("every start and crash is counted once", counted);
  tell("one number never has two reports", once);
  tell("the reports go on when the flash works again", goesOn);
}

void notSaved() {
  LittleFS.files.clear();
  start();
  run(4 * kMin);
  LittleFS.commits = false;
  expect("a deletion that cannot be kept is refused", !miniDiag.askForget() && !miniDiag.forgetting());
  healFlash();
  run(2 * kMin);
  expect("and works later", miniDiag.askForget());
  start();
  run(59 * kMin);
  expect("the wish is kept over a start, first request after an hour",
         miniDiag.forgetting() && miniDiag.job(hostMillis) == MiniDiag::Job::None);
  run(2 * kMin);
  const std::string text = LittleFS.files[kReport];
  bool asked = true;
  for (const int status : {400, 413, 403, 0}) {
    asked = asked && answer(status) == MiniDiag::Job::Forget && miniDiag.forgetting();
    run(61 * kMin);
    start();
    run(61 * kMin);
  }
  expect("a deletion that was refused or not sent is asked for again, also after a start", asked && miniDiag.forgetting());
  expect("and no report is made meanwhile", LittleFS.files[kReport] == text);
  LittleFS.removesLeft = 0;
  expect("the report cannot be deleted from flash: asked again later",
         answer(204) == MiniDiag::Job::Forget && miniDiag.forgetting());
  healFlash();
  run(61 * kMin);
  const std::string old = report()["id"];
  expect("then it is done", answer(204) == MiniDiag::Job::Forget && !miniDiag.forgetting());
  run(16 * kMin);
  expect("and the next report has a new number", answer(204) == MiniDiag::Job::Report && report()["id"] != old);
  run(61 * kMin);
  LittleFS.removesLeft = 0;
  expect("a factory reset tells that it did not work", !miniDiag.clear());
  healFlash();
  LittleFS.files.erase(kState);   // the reset lost its power after the first file
  start();
  expect("no report and no hours of the number before",
         !LittleFS.files.count(kReport) && !LittleFS.files.count(kHours));
}

/** Gives every text of the settings and every number of a place a mark, and
 *  looks for the marks in the report. */
void nothingPrivate() {
  for (String* text : {&settings.apSsid, &settings.apPass, &settings.hostname, &settings.auth.user,
                       &settings.auth.pass, &settings.wifi[0].ssid, &settings.wifi[0].pass,
                       &settings.clock.tz, &settings.clock.miniEvents})
    *text = "SECRETMARK";
  ClockSettings& c = settings.clock;
  const auto mark = [](auto& text) { strlcpy(text, "SECRETMARK", sizeof text); };
  mark(c.weatherName);
  mark(c.weather2Name);
  mark(c.miniDistrictKey);
  mark(c.miniDistrictName);
  mark(c.miniPowerOperator);
  mark(c.miniPowerGroup);
  mark(c.miniShellyHost);
  mark(c.miniSvitlobotKey);
  mark(c.miniSvitlobotHost);
  mark(c.clock2Label);
  mark(settings.mqtt.host);
  mark(settings.mqtt.user);
  mark(settings.mqtt.pass);
  mark(settings.mqtt.topic);
  settings.mqtt.enabled = true;
  c.miniAlertRegion = 7777;
  c.lat = c.weather2Lat = 77.77f;
  LittleFS.files.clear();
  start();
  run(4 * kMin);
  const std::string text = LittleFS.files[kReport];
  bool clean = !text.empty();
  for (const char* part : {"SECRET", "7777", "77.7"}) clean = clean && text.find(part) == std::string::npos;
  expect("no name, password, key, address or place in a report", clean);
  expect("only the names of the features", report()["on"].size() > 0 && text.find("\"mqtt\"") != std::string::npos);
}
}  // namespace

int main() {
  ESP.randomStep = 0x9E3779B9;
  firstReport();
  sameUntilTaken();
  crash();
  crashWhileSending();
  noMemoryToSend();
  offline();
  refused();
  forget();
  forgetInTheHour();
  troubles();
  tooOld();
  notSaved();
  for (const bool powerLost : {false, true})
    for (const bool forget : {false, true}) brokenFlash(powerLost, forget);
  nothingPrivate();
  if (failures) std::printf("%d checks failed\n", failures);
  return failures ? 1 : 0;
}
