// Host test of the turns of the three sports files: calendar, Formula 1
// tables and football. tests/test_sports_schedule.py cuts the real service
// loop out of src/MiniClient.cpp into schedule_code.inc and builds it
// together with the stand-ins below. The clock is moved by hand, and a
// download takes as long as the test says.
//
// This is not a measurement: the real time and memory of a download have
// to be measured on the panel.
#define USP_MINI_TARGETS 1
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include <ArduinoJson.h>

#include "MiniData.h"
#include "MiniFlashText.h"
#include "MiniLinkWatch.h"
#include "MiniPollPolicy.h"
#include "MiniPowerBudget.h"
#include "MiniPowerCalendar.h"
#include "MiniTrustDer.h"   // the real numbers of the certificate lists
#include "MiniWeatherTrust.h"
#include "Net.h"
#include "TlsGate.h"
#include "WaitingClients.h"
#define private public   // the test looks at the state of each file
#include "MiniClient.h"
#undef private
#include "MiniFunctions.h"

// ---- The world around the panel ---------------------------------------------
namespace {
constexpr uint32_t kMinute = 60000, kHour = 60 * kMinute;
constexpr uint32_t kStepMs = 50;               // one pass of the main loop
constexpr uint32_t kMadeAt = 1800000000;       // when the sample files were made
constexpr uint32_t kPlenty = 40000;            // free memory of a quiet panel
constexpr uint32_t kAlertTakesMs = 1500;       // a usual alert check
unsigned long startedAt = 0;                   // millis() when a case began
uint32_t freeHeap = kPlenty;
bool tableMemory = true;                       // false: no memory for the tables
bool calendarFails = false;                    // the server gives no calendar
uint32_t downloadMs = 0;                       // how long an optional download takes

uint32_t sinceStart() { return uint32_t(millis() - startedAt); }
time_t panelTime(time_t*) { return time_t(kMadeAt + 60 + sinceStart() / 1000); }
struct FakeEsp {
  uint32_t getFreeHeap() const { return freeHeap; }
} fakeEsp;
}  // namespace

// The files' data are the only objects taken with new(std::nothrow) here.
void* operator new(size_t size, const std::nothrow_t&) noexcept {
  return tableMemory ? std::malloc(size) : nullptr;
}

const TlsGateStats& tlsGateStats() {
  static const TlsGateStats none;
  return none;
}
bool clockSynced() { return true; }
bool clockTrusted() { return true; }
bool netConnected() { return true; }
namespace loopdiag {
void mark(char) {}
}

namespace uspmini {
struct PowerRuntime {   // no power schedule here
  PowerSnapshot snapshot;
  struct { bool groupNext() const { return false; } } poll;
};
namespace {
const char kAlertUrl[] = "kyiv";
constexpr uint32_t kPowerStackGate = 1800, kPowerHeapGate = 24576;
constexpr uint32_t kPowerFaultHoldMs = 900000;

struct Session {
  void clear() {}
} alertSession;
uint32_t platformMaxFreeBlock() { return 20000; }
uint32_t currentStack() { return 3000; }
bool restartedAfterFault() { return false; }
void webPortalMakeRoom(const waitingclients::Room&) {}
bool webPortalNeedsNetwork() { return false; }
Rejoin netRejoin() { return Rejoin::NotNow; }
LinkWatch g_linkWatch;   // the requests here never fail in its way
bool webPortalTakingLargeBody() { return false; }
bool startPowerDay(PowerSnapshot&, int64_t) { return false; }

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  TrustRef trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  uint32_t maxAgeSec = 0;
  bool alertPoll = false;
  bool rsaOnly = false;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};
void useShortDeadline(FetchRequest&) {}

// Good files, as short as they can be.
const char kCalendar[] = R"({"v":1,"t":1800000000,"f1":[]})";
const char kF1[] = R"({"v":1,"t":1800000000,"race":{"n":"a","rows":[]},)"
                   R"("drivers":{"n":"b","rows":[]},"teams":{"n":"c","rows":[]}})";
const char kFootball[] = R"({"v":1,"t":1800000000,"table":{"n":"d","rows":[]},"m":[]})";
const char kQuiet[] = R"({"current":{"state":0,"causes":[],"created_at":"2026-12-17"}})";

/** What the test counts for one file. */
struct Count {
  uint32_t sent = 0, refused = 0;   // downloads; refused for lack of memory
  uint32_t lastAt = 0;              // time of the last try since the start
  uint32_t shortest = UINT32_MAX;   // the shortest time between two tries
  uint32_t longest = 0;             // the longest one, the first wait included
};
Count counts[kSportsFileCount];

void note(Count& count, bool refused) {
  const uint32_t now = sinceStart(), wait = now - count.lastAt;
  if (count.sent + count.refused && wait < count.shortest) count.shortest = wait;
  if (wait > count.longest) count.longest = wait;
  count.lastAt = now;
  ++(refused ? count.refused : count.sent);
}

/** The place of the file with this address, or -1. */
int sportsFile(const std::string& url) {
  if (url.find("/sports.json") != std::string::npos) return int(SportsFile::Calendar);
  if (url.find("/f1-tables.json") != std::string::npos) return int(SportsFile::F1);
  if (url.find("/football-") != std::string::npos) return int(SportsFile::Football);
  return -1;
}

/** Put the end of one request into its report. */
bool finish(const FetchReport& out, int status, const char* error) {
  out.diag.status = status;
  out.error = error;
  return !*error;
}

/** One download: the memory check of the firmware, the time, the answer. */
bool fetch(const FetchRequest& rq, JsonDocument& doc, const FetchReport& out) {
  const bool alert = !strcmp(rq.url, kAlertUrl);
  const int file = sportsFile(rq.url);
  out.diag = FetchDiag{};
  const bool refused = freeHeap < tlsFreeNeed(rq.rx, tlsTrustHeap(alert, rq.alertPoll));
  if (file >= 0) note(counts[file], refused);
  if (refused) return finish(out, 0, "TLS heap before trust");
  hostMillis += alert ? kAlertTakesMs : downloadMs;
  if (!alert && file < 0) return finish(out, 404, "HTTP status");   // the fuel files
  if (file == int(SportsFile::Calendar) && calendarFails)
    return finish(out, -1, "HTTP transport");
  const char* const files[] = {kCalendar, kF1, kFootball};
  const bool good = !deserializeJson(doc, alert ? kQuiet : files[file]);
  return finish(out, 200, good ? "" : "invalid JSON");
}
}  // namespace

// ---- The other sources ------------------------------------------------------
// The exchange rate stands for a rival that always wants the next turn.
bool MiniClient::currencyDue(uint32_t) const { return true; }
void MiniClient::serviceCurrency() {
  hostMillis += downloadMs;
  networkDone_ = millis();
  networkTried_ = true;
}
bool MiniClient::weather2Due(uint32_t) const { return false; }
bool MiniClient::updateDue(uint32_t) const { return false; }
bool MiniClient::cryptoDue(uint32_t) const { return false; }
bool MiniClient::airDue(uint32_t) const { return false; }
bool MiniClient::targetsDue(uint32_t) { return false; }
bool MiniClient::ballisticDue(uint32_t) const { return false; }
bool MiniClient::servicePower(uint32_t) { return false; }
bool MiniClient::serviceLan(uint32_t, bool) { return false; }
RegionalDisplay MiniClient::regionalDisplay() const { return RegionalDisplay::Unknown; }
Mains MiniClient::svitlobotMains() const { return Mains{}; }
void MiniClient::serviceWeather2() {}
void MiniClient::serviceUpdate() {}
void MiniClient::serviceCrypto() {}
void MiniClient::serviceAir() {}
void MiniClient::serviceTargets() {}
void MiniClient::serviceBallistic() {}
void MiniClient::serviceWeather() {}
void MiniClient::serviceRegionalAlert() {}
void MiniClient::serviceHostWatch(uint32_t) {}
void MiniClient::expireUpdateNotice(uint32_t) {}
void MiniClient::expireRates(uint32_t) {}
void MiniClient::expireCrypto(uint32_t) {}
void MiniClient::expireAir(uint32_t) {}

#define time panelTime
#define ESP fakeEsp
#include "schedule_code.inc"
}  // namespace uspmini
#include "MiniFuelFeed.cpp"   // the real requests for the fuel prices
namespace uspmini {
// The table with the fuel prices as its only row, without the drawing.
const PanelFunction kPanelFunctions[] = {{
    Page::Fuel, nullptr,
    [](uint32_t now) { return fuelFeed.due(now) >= 0; },
    [](MiniClient& client, uint32_t now) { fuelFeed.ask(client, fuelFeed.due(now)); },
    nullptr, nullptr, nullptr, nullptr}};
static_assert(sizeof(kPanelFunctions) / sizeof(*kPanelFunctions) == kPanelFunctionCount,
              "this test has every row of the table");
#undef ESP
#undef time

namespace {
constexpr uint8_t kAllViews = 63;
constexpr int kCalendarFile = int(SportsFile::Calendar);
// Two turns of the rival and of the fuel can come first, each after an
// alert check, and a download may wait for the next free time.
constexpr uint32_t kTurnMs = 2 * kMinute;

/** A panel with all three sports files and the fuel prices switched on. */
void begin(MiniClient& client) {
  hostMillis = startedAt = 0xFFFFFFFFul - 5 * kMinute;   // millis() soon starts from 0 again
  freeHeap = kPlenty;
  tableMemory = true;
  calendarFails = false;
  downloadMs = kPowerHandshakeMs + kPowerHttpMs;   // the slowest that ends in time
  for (Count& count : counts) count = Count{};
  client.weatherEnabled_ = false;
  fuelFeed = FuelFeed{};
  fuelFeed.choose(client, kFuelAll);
  client.setSports(kAllViews, 0);
}

/** Let the main loop run for `ms` milliseconds. */
void run(MiniClient& client, uint32_t ms) {
  const unsigned long end = hostMillis + ms;
  while (hostMillis < end) {
    client.service();
    hostMillis += kStepMs;
  }
}

/** Downloads of all three sports files so far. */
uint32_t sportsSent() {
  uint32_t sent = 0;
  for (const Count& count : counts) sent += count.sent;
  return sent;
}

/** Alert checks went on, none later than an optional download may make it. */
void checkAlerts(const MiniClient& client, uint32_t ranMs, uint32_t mostLateMs) {
  assert(client.alertLateMaxMs_ <= mostLateMs);
  const uint32_t longestRound = client.alertDelay_ + kAlertTakesMs + kPowerAlertSlackMs;
  assert(client.alertChecks_ >= ranMs / (longestRound + kStepMs) - 1);
}

// The calendar never comes, and every download takes as long as it may.
// The two other files still come at their usual times.
void testFailingCalendar() {
  MiniClient client;
  begin(client);
  calendarFails = true;
  run(client, 24 * kHour);
  assert(!client.sports() && client.f1Tables_ && client.football_);
  assert(counts[int(SportsFile::F1)].longest <= kSportsPollMs + kTurnMs);
  assert(counts[int(SportsFile::Football)].longest <= kFootballPollMs + kTurnMs);
  assert(counts[kCalendarFile].shortest >= currencyDelay(false, -1));   // no quick repeats
  checkAlerts(client, 24 * kHour, kPowerAlertSlackMs + kStepMs);
}

// The sports files get one turn in 14 minutes, longer than the pause after
// a failure (10 minutes): the calendar is due again each time, and must not
// take the turns of the other two.
void testRareTurns() {
  MiniClient client;
  begin(client);
  calendarFails = true;
  client.alertRx_ = 512;   // the alert check itself always fits
  for (uint32_t turn = 1; turn <= 6; ++turn) {
    freeHeap = kPlenty;
    while (sportsSent() < turn) run(client, kStepMs);
    freeHeap = kPowerHeapGate - 1;
    run(client, 14 * kMinute);
  }
  assert(client.f1Tables_ && client.football_);
  assert(counts[kCalendarFile].sent > 1);
}

// Too little memory for optional downloads: none is even tried, and no
// alert check is late. With memory again all files come.
void testLowMemory() {
  MiniClient client;
  begin(client);
  freeHeap = kPowerHeapGate - 1;
  client.alertRx_ = 512;   // the alert check itself still fits
  run(client, 6 * kHour);
  for (const Count& count : counts) assert(!count.sent && !count.refused);
  checkAlerts(client, 6 * kHour, kStepMs);
  freeHeap = kPlenty;
  run(client, 10 * kMinute);
  assert(client.sports() && client.f1Tables_ && client.football_);
}

// Memory passes the first check and not the one before a secure
// connection: a refused download takes no time, and each file is tried
// again only after the pause.
void testRefusedDownloads() {
  MiniClient client;
  begin(client);
  freeHeap = tlsFreeNeed(4096, kTlsShortTrustHeap);   // an alert check fits
  assert(freeHeap >= kPowerHeapGate && freeHeap < tlsFreeNeed(4096));
  run(client, 6 * kHour);
  for (const Count& count : counts) {
    assert(!count.sent && count.refused > 6);
    assert(count.shortest >= currencyDelay(false, 0));
  }
  checkAlerts(client, 6 * kHour, kPowerAlertSlackMs + kStepMs);
}

// A download refused for lack of memory: what is on the screen stays, and
// the file is asked again after the pause, however often it is refused.
void testRefusedKeepsData() {
  MiniClient client;
  begin(client);
  run(client, 10 * kMinute);
  const SportsSchedule* calendar = client.sports();
  assert(calendar && client.f1Tables_ && client.football_);
  freeHeap = tlsFreeNeed(4096, kTlsShortTrustHeap);   // an alert check fits
  run(client, 12 * kHour);
  assert(client.sports() == calendar && client.f1Tables_ && client.football_);
  assert(!strcmp(client.sportsError(SportsFile::Calendar), "TLS heap before trust"));
  const uint32_t sent = counts[kCalendarFile].sent;
  freeHeap = kPlenty;
  run(client, currencyDelay(false, 0) + kTurnMs);
  assert(counts[kCalendarFile].sent == sent + 1 && !*client.sportsError(SportsFile::Calendar));
}

// No memory for a new table: the one on the screen stays.
void testTableMemory() {
  MiniClient client;
  begin(client);
  run(client, 10 * kMinute);
  const SportsSchedule* calendar = client.sports();
  const F1Tables* f1 = client.f1Tables_.get();
  const FootballBoard* football = client.football_.get();
  assert(calendar && f1 && football);
  tableMemory = false;
  run(client, 7 * kHour);
  assert(counts[int(SportsFile::F1)].sent > 1 && counts[int(SportsFile::Football)].sent > 1);
  assert(counts[kCalendarFile].sent > 1 && client.sports() == calendar);
  assert(client.f1Tables_.get() == f1 && client.football_.get() == football);
  // While a new table is read, the old one is there too. By then the
  // secure connection is closed (fetch() in MiniClient.cpp), so the panel
  // has the memory of a connection free for it.
  static_assert(sizeof(SportsSchedule) + sizeof(F1Tables) + sizeof(FootballBoard) <= 1024,
                "tables kept in memory");
  static_assert(2 * (sizeof(F1Tables) + sizeof(FootballBoard)) < TLS_HANDSHAKE_COST / 4,
                "a table is read in a part of the memory of a connection");
}

/** Take the memory of the alert checks away until one of them is skipped. */
void skipOneCheck(MiniClient& client) {
  const uint8_t before = client.alertRetry_.skips;
  freeHeap = client.alertRoom().free - 1;
  while (client.alertRetry_.skips == before) run(client, kStepMs);
}

// One skipped alert check passes by itself, however often it comes with a
// good one in between: the sports files stay.
void testOneSkippedCheck() {
  MiniClient client;
  begin(client);
  run(client, 10 * kMinute);
  const SportsSchedule* calendar = client.sports();
  const F1Tables* f1 = client.f1Tables_.get();
  const FootballBoard* football = client.football_.get();
  assert(calendar && f1 && football);
  for (int time = 0; time < 3; ++time) {
    skipOneCheck(client);
    freeHeap = kPlenty;
    while (client.alertStarved()) run(client, kStepMs);   // the next one is good
    assert(client.sports() == calendar && client.f1Tables_.get() == f1 &&
           client.football_.get() == football);
    for (int file = 0; file < kSportsFileCount; ++file)
      assert(!*client.sportsError(SportsFile(file)));
  }
}

// Two alert checks in a row are not sent for lack of memory: the panel gives
// up what it has of the three files, and asks for them again only after the
// pause.
void testAlertsNeedMemory() {
  MiniClient client;
  begin(client);
  run(client, 10 * kMinute);
  assert(client.sports() && client.f1Tables_ && client.football_);
  const uint32_t sent = sportsSent();
  const unsigned revision = client.sportsRevision();
  skipOneCheck(client);
  assert(client.sports() && client.sportsRevision() == revision);
  skipOneCheck(client);
  assert(!client.sports() && !client.f1Tables_ && !client.football_);
  assert(client.sportsRevision() != revision);   // the screen is drawn again
  for (int file = 0; file < kSportsFileCount; ++file)
    assert(!strcmp(client.sportsError(SportsFile(file)), "paused: alert checks need the memory"));
  freeHeap = kPlenty;
  run(client, kSportsYieldMs - kMinute);
  assert(!client.alertStarved() && sportsSent() == sent);
  run(client, kMinute + 2 * kTurnMs);
  assert(client.sports() && client.f1Tables_ && client.football_);
  assert(sportsSent() == sent + kSportsFileCount);
}

// A file that waits longer after its failures keeps that pause.
void testFailedFileKeepsItsPause() {
  MiniClient client;
  begin(client);
  calendarFails = true;
  run(client, 3 * kHour);
  const auto& calendar = client.sportsFeeds_[kCalendarFile];
  const uint32_t at = calendar.at, delay = calendar.delay;
  skipOneCheck(client);
  skipOneCheck(client);
  assert(!client.f1Tables_ && calendar.at == at && calendar.delay == delay);
  assert(!strcmp(client.sportsError(SportsFile::Calendar), "HTTP transport"));
}
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testFailingCalendar();
  testRareTurns();
  testLowMemory();
  testRefusedDownloads();
  testRefusedKeepsData();
  testTableMemory();
  testOneSkippedCheck();
  testAlertsNeedMemory();
  testFailedFileKeepsItsPause();
  std::printf("PASS: turns of the sports files, alert checks on time; the files take %u + %u + %u bytes\n",
              unsigned(sizeof(SportsSchedule)), unsigned(sizeof(F1Tables)), unsigned(sizeof(FootballBoard)));
}
