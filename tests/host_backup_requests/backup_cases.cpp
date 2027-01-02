// Host test of the requests to the backup source of the outage schedule.
// tests/test_backup_requests.py cuts the real functions out of
// src/MiniClient.cpp into backup_types.inc and backup_code.inc and builds
// them together with the stand-in for the server below. The server can
// change the file between two requests and send a wrong part of it.
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "MiniFilePart.h"
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniPowerBackup.h"
#include "MiniPowerBudget.h"
#include "MiniPowerPoll.h"
#include "MiniPowerSpan.h"
#include "MiniTrustDer.h"   // the real numbers of the certificate lists
#include "MiniWeatherTrust.h"
#define private public   // the test calls the request itself
#include "MiniClient.h"
#undef private

#define FPSTR(text) (text)

// The panel asks for the memory of a schedule scan this way. A test can refuse it.
static bool memoryRefused = false;
void* operator new(size_t size, const std::nothrow_t&) noexcept {
  return memoryRefused ? nullptr : std::malloc(size ? size : 1);
}
void* operator new(size_t size) {
  void* const memory = std::malloc(size ? size : 1);
  if (!memory) std::abort();
  return memory;
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, size_t) noexcept { std::free(memory); }

namespace uspmini {
namespace {

constexpr int64_t kToday = 1798063200LL;      // 2026-12-24 00:00 in Kyiv
constexpr int64_t kTomorrow = kToday + 86400;
constexpr int64_t kNow = kToday + 20 * 3600;
// The code under test asks for the time of day here.
int64_t hostTime(std::nullptr_t) { return kNow; }

// More free memory and stack than the code under test asks for.
HostEsp ESP;
constexpr uint32_t kPowerStackGate = 1800;
uint32_t currentStack() { return 4000; }
uint32_t platformMaxFreeBlock() { return 20000; }

// The parts of the request types of MiniClient.cpp that are used here.
struct FetchRequest {
  const char* url;
  TrustRef trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  uint32_t maxAgeSec = 0;
  std::unique_ptr<char[]>* ownedUrl = nullptr;
  const char* range = nullptr;
  FileVersion* version = nullptr;
  char* tag = nullptr;
  bool dated = false;
  uint32_t hubAgeSec = 0;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};

/** One version of the file and its version mark. */
struct Version {
  std::string text, etag;
};

/** What the server does with one request. */
struct Answer {
  const Version* file;
  int shift = 0;            // send a part that begins this much later
  bool chunked = false;     // send no length
};

std::vector<Answer> answers;   // for the next requests, in order
std::vector<std::string> asked;   // the ranges of the requests so far

/** The answer's headers, as the HTTP client of the panel gives them. */
class FetchHttp {
 public:
  FetchHttp(const Answer& answer, const std::string& range) : answer_(answer) {
    const int total = int(answer.file->text.size());
    int to = total - 1;
    if (range.compare(0, 7, "bytes=-") == 0) from_ = total - atoi(range.c_str() + 7);
    else sscanf(range.c_str(), "bytes=%d-%d", &from_, &to);
    from_ = (from_ < 0 ? 0 : from_) + answer.shift;
    to = to + answer.shift < total ? to + answer.shift : total - 1;
    body = answer.file->text.substr(size_t(from_), size_t(to - from_ + 1));
    range_ = "bytes " + std::to_string(from_) + "-" + std::to_string(to) + "/" +
             std::to_string(total);
  }
  int getSize() const { return answer_.chunked ? -1 : int(body.size()); }
  bool ageOk(uint32_t) const { return true; }
  String transfer() const { return answer_.chunked ? "chunked" : ""; }
  String encoding() const { return ""; }
  String contentRange() const { return range_; }
  String etag() const { return answer_.file->etag; }
  std::string body;

 private:
  Answer answer_;
  int from_ = 0;
  std::string range_;
};

#include "backup_types.inc"
// The namespace of the helpers ends inside that file.

struct PowerRuntime {
  PowerSnapshot snapshot;
  PowerSummary summary;
  PowerPoll poll;
  char op[41] = "dtek-kem", group[13] = "10.1";
  bool noPlan = false;
  PowerBackup backup;
};

namespace {
/** Gives the body to a scan, as the class of the same name in the panel. */
class BodySink {
 public:
  virtual ~BodySink() = default;
  virtual size_t limit() const = 0;
  virtual bool read(const std::string& body) = 0;
};
template <class Scan> class ScanSink final : public BodySink {
 public:
  ScanSink(Scan& scan, const char*) : scan_(scan) {}
  size_t limit() const override { return Scan::kBytes; }
  bool read(const std::string& body) override {
    for (const char c : body) {
      if (scan_.done()) return true;
      if (!scan_.feed(c)) return false;
    }
    return true;
  }

 private:
  Scan& scan_;
};

bool fetchBody(const FetchRequest& rq, BodySink& sink, const FetchReport& out) {
  assert(!answers.empty() && rq.range);
  asked.push_back(rq.range);
  FetchHttp http(answers.front(), rq.range);
  answers.erase(answers.begin());
  out.diag.status = 206;
  int expected = 0;
  bool chunked = false;
  if (!checkHeaders(http, rq, sink.limit(), expected, chunked, out.error)) return false;
  const bool ok = sink.read(http.body);
  out.error = ok ? "" : "backup incomplete or invalid";
  return ok;
}
}  // namespace

#define time(where) hostTime(where)
#include "backup_code.inc"
#undef time

namespace {

/** 24 hours with the same value for group 10.1 of one day. */
std::string day(int64_t midnight, const char* value) {
  std::string out = "\"" + std::to_string(midnight) + "\":{\"GPV10.1\":{";
  for (int hour = 1; hour <= 24; ++hour)
    out += (hour > 1 ? ",\"" : "\"") + std::to_string(hour) + "\":\"" + value + "\"";
  return out + "}}";
}

/**
 * A version of the file. Tomorrow begins far behind the first part, as in
 * Kyiv, and both days have the same value, so a mix of versions is seen.
 */
Version version(char mark, const char* value, bool emergency) {
  Version v;
  // Each version has its own change time: "a" is :01 and "b" is :02.
  v.text = std::string("{\"lastUpdated\":\"2026-12-24T06:00:0") + char(mark - 'a' + '1') +
           "Z\",\"fact\":{\"data\":{" + day(kToday, value) + "," + std::string(39000, ' ') +
           day(kTomorrow, value) + "}},\"preset\":{}," + std::string(40000, ' ') +
           "\"attention\":\"" + (emergency ? "Екстрені відключення" : "") +
           "\",\"lastUpdateStatus\":{\"ok\":true}}";
  v.etag = "\"" + std::string(64, mark) + "\"";
  return v;
}

const Version kOld = version('a', "no", true);     // off all day, emergency
const Version kNew = version('b', "yes", false);   // on all day, in force

const std::string kNote = kBackupNoteRange;
const std::string kPlan = kBackupPlanRange;
const std::string kNextDay = kBackupTomorrowRange;

/** The panel with a backup source, right after SvitloPulse has failed. */
struct Panel {
  Panel() {
    client.powerRuntime_ = &power;
    strcpy(power.backup.region, "kyiv");
    power.poll.setBackup(true);
    assert(power.poll.nextIf(0, [] { return true; }) == PowerRequest::Summary);
    power.poll.finish(PowerRequest::Summary, 0, false, -1);
  }
  ~Panel() { client.powerRuntime_ = nullptr; }

  /** Run the backup requests that follow, with these answers. */
  void run(std::vector<Answer> next) {
    answers = next;
    asked.clear();
    while (power.poll.backupNext()) {
      hostMillis += 2000;
      const auto request = power.poll.nextIf(uint32_t(hostMillis), [] { return true; });
      if (request != PowerRequest::None) client.serviceBackup(power, request);
    }
    assert(answers.empty());   // exactly this many requests
  }

  PowerRuntime power;
  MiniClient client;
};

/** True when all that the panel shows comes from this version of the file. */
bool shows(const Panel& panel, const Version& v) {
  const PowerSnapshot& s = panel.power.snapshot;
  const auto kind = &v == &kOld ? PowerSlot::Off : PowerSlot::NotPlanned;
  return s.backup && s.emergency == (&v == &kOld) && s.today.count == 1 &&
         s.changedAt % 60 == (&v == &kOld ? 1 : 2) &&
         s.today.slots[0].kind == kind && s.tomorrow.count == 1 &&
         s.tomorrow.slots[0].kind == kind;
}

void testOneVersion() {
  for (const Version* v : {&kOld, &kNew}) {
    hostMillis = 0;
    Panel panel;
    panel.run({{v}, {v}, {v}});
    assert(shows(panel, *v) && textEmpty(panel.power.backup.error));
    assert((asked == std::vector<std::string>{kNote, kPlan, kNextDay}));
  }
}

// The file changes after the first or after the second request: the parts
// are read again, and in the end all of them are from the new version.
void testChangedFile() {
  hostMillis = 0;
  Panel second;
  second.run({{&kOld}, {&kNew}, {&kNew}, {&kNew}, {&kNew}});
  assert(shows(second, kNew));
  assert(second.client.sourceFails().of(Source::Backup) == 1);   // the refused part
  assert((asked == std::vector<std::string>{kNote, kPlan, kNote, kPlan, kNextDay}));

  hostMillis = 0;
  Panel third;
  third.run({{&kOld}, {&kOld}, {&kNew}, {&kNew}, {&kNew}, {&kNew}});
  assert(shows(third, kNew));
  assert((asked == std::vector<std::string>{kNote, kPlan, kNextDay, kNote, kPlan, kNextDay}));
}

// The versions change at every request. The parts are read again only once;
// nothing of a refused part is used.
void testNoEndlessRequests() {
  hostMillis = 0;
  Panel plan;
  plan.run({{&kOld}, {&kNew}, {&kOld}, {&kNew}});
  assert(!plan.power.snapshot.backup && !plan.power.snapshot.today.count);
  assert(plan.power.backup.version.changed() && !textEmpty(plan.power.backup.error));

  hostMillis = 0;
  Panel tomorrow;
  tomorrow.run({{&kOld}, {&kOld}, {&kNew}, {&kOld}, {&kOld}, {&kNew}});
  assert(tomorrow.power.snapshot.emergency && tomorrow.power.snapshot.today.count == 1);
  assert(!tomorrow.power.snapshot.tomorrow.count);
}

// Code 206 with another part, or with no length: refused at once, without
// another attempt, and the schedule on the screen stays.
void testWrongPart() {
  for (const bool chunked : {false, true}) {
    const Answer good{&kNew}, wrong{&kNew, chunked ? 0 : 100, chunked};
    for (const std::vector<Answer>& next :
         {std::vector<Answer>{wrong}, {good, wrong}, {good, good, wrong}}) {
      hostMillis = 0;
      Panel panel;
      panel.power.snapshot.snapshotAt = 1;   // what was on the screen before
      panel.run(next);
      const bool today = next.size() == 3;
      assert(!textEmpty(panel.power.backup.error));
      assert(panel.power.snapshot.backup == today && !panel.power.snapshot.tomorrow.count);
      assert(today || panel.power.snapshot.snapshotAt == 1);
    }
  }
}

/** One good round of the main source at `now`; `today` is its plan. */
void askMain(Panel& panel, const std::string& today) {
  PowerRuntime& p = panel.power;
  const std::string body =
      "{\"at\":\"2026-12-24T18:00:00Z\",\"group\":{\"key\":\"dtek-kem:10.1\","
      "\"operator_id\":\"dtek-kem\",\"group\":\"10.1\",\"class\":\"planned\",\"today\":[" +
      today + "],\"tomorrow\":[],\"plan_status\":\"applies\"},\"operator\":{\"id\":\"dtek-kem\","
      "\"updated_at\":\"2026-12-24T17:59:00Z\",\"stale\":false},\"rev\":5}";
  hostMillis += 900000;
  assert(p.poll.nextIf(uint32_t(hostMillis), [] { return true; }) == PowerRequest::Summary);
  assert(panel.client.acceptPower(p, true, PowerSummary{5, kNow, true, 0}, "", 0));
  p.poll.finish(PowerRequest::Summary, uint32_t(hostMillis), true, 200, 0, p.noPlan);
  hostMillis += 2000;
  assert(p.poll.nextIf(uint32_t(hostMillis), [] { return true; }) == PowerRequest::Group);
  assert(panel.client.acceptPower(p, false, {}, body.data(), body.size()));
  p.poll.finish(PowerRequest::Group, uint32_t(hostMillis), true, 200, 0, p.noPlan);
}

// SvitloPulse answers well but without a plan for today, as in Ternopil on
// 2026-12-30. Both sources together give the plan, and no answer is a failure.
void testNoPlanToday() {
  hostMillis = 0;
  Panel panel;
  panel.run({{&kNew}, {&kNew}, {&kNew}});
  panel.power.snapshot = {};   // as after a start
  askMain(panel, "");
  assert(!panel.power.snapshot.backup && !panel.power.snapshot.today.count);
  panel.run({{&kNew}, {&kNew}, {&kNew}});
  assert(shows(panel, kNew));
  askMain(panel, "");
  assert(shows(panel, kNew) && textEmpty(panel.client.powerError()));
  panel.run({{&kNew}, {&kNew}, {&kNew}});
  askMain(panel, "{\"start\":\"2026-12-24T08:00:00+02:00\",\"end\":\"2026-12-24T09:00:00+02:00\","
                 "\"kind\":\"off\"}");
  assert(!panel.power.snapshot.backup && panel.power.snapshot.today.slots[0].start == 480);
  assert(!panel.power.poll.backupNext());
}

// SvitloPulse fails and the operator has not published today's plan (Rivne):
// one round of two requests, a good answer and no failure.
void testAwaited() {
  Version file = kNew;
  file.text = "{\"fact\":{\"data\":{},\"today\":" + std::to_string(kToday) + "},\"preset\":{}," +
              std::string(5000, ' ') + "\"attention\":null,\"lastUpdateStatus\":{\"ok\":true}}";
  hostMillis = 0;
  Panel panel;
  panel.run({{&file}, {&file}});
  assert(panel.power.snapshot.waiting && textEmpty(panel.power.backup.error));
  assert(panel.client.sourceFails().of(Source::Backup) == 0);
  assert((asked == std::vector<std::string>{kNote, kPlan}));
}

void testNoVersionMark() {
  for (const char* etag : {"", "W/\"abc\""}) {
    Version file = kNew;
    file.etag = etag;
    hostMillis = 0;
    Panel panel;
    panel.run({{&file}});
    assert(!panel.power.snapshot.backup);
    assert(!strcmp(panel.power.backup.error, "file version unknown"));
  }
}

// The parts came, then there is no memory to ask for one again. It was not
// sent, so the answer before it must not make it a failure of the source.
void testNoMemoryForPlan() {
  hostMillis = 0;
  Panel panel;
  panel.run({{&kNew}, {&kNew}, {&kNew}});
  asked.clear();
  memoryRefused = true;
  panel.client.serviceBackup(panel.power, PowerRequest::BackupPlan);
  memoryRefused = false;
  assert(asked.empty() && !strcmp(panel.power.backup.error, "allocation"));
  assert(!panel.client.sourceFails().of(Source::Backup));
  assert(panel.client.sourceFails().unsent() == 1);
}

}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testOneVersion();
  testChangedFile();
  testNoEndlessRequests();
  testWrongPart();
  testNoVersionMark();
  testNoPlanToday();
  testAwaited();
  testNoMemoryForPlan();
  std::puts("PASS: backup requests: the right part, one version, one more attempt");
}
