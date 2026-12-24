// Tries emergency outages on a computer: reading "class":"emergency" and
// "restore_at" from a schedule answer (src/MiniPowerSpan.h) and the top
// line of the power card for it (src/MiniPowerDisplayBoundary.h). Build
// and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_emergency.cpp -o /tmp/test_power_emergency
//   /tmp/test_power_emergency
//
// The answer below is a real one (cek-dnipro, group 1.1, 2026-12-14) with
// only the "class" value changed for the emergency cases.
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniPowerSpan.h"
#include "MiniPowerDisplayBoundary.h"

using namespace uspmini;

namespace {

// Prints one check and gives 1 when it failed.
int check(const char* name, bool ok) {
  std::printf("%-55s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// 2026-12-14 01:10:33 UTC = 03:10 in Kyiv: the time of the answer.
constexpr int64_t kAt = 1797210633LL;
constexpr uint32_t kNanos = 506354275u;
constexpr uint32_t kRev = 70496;

// The answer with the given class and with or without "restore_at".
std::string answer(const char* cls, bool restore) {
  std::string text =
      "{\"at\":\"2026-12-14T01:10:33.506354275Z\",\"group\":{\"key\":\"cek-dnipro:1.1\","
      "\"operator_id\":\"cek-dnipro\",\"group\":\"1.1\",\"state\":\"off\",\"fact\":\"maybe\","
      "\"fact_on\":13,\"fact_off\":2,\"class\":\"";
  text += cls;
  text += "\",\"p_off\":0.845,\"confidence\":0.38,\"coverage\":0,\"evidence\":15,"
          "\"next_at\":\"2026-12-14T04:00:00+02:00\",\"next_state\":\"on\",";
  if (restore) text += "\"restore_at\":\"2026-12-14T04:00:00+02:00\",";
  text += "\"today\":[{\"start\":\"2026-12-14T00:00:00+02:00\",\"end\":\"2026-12-14T04:00:00+02:00\","
          "\"kind\":\"off\"},{\"start\":\"2026-12-14T07:30:00+02:00\","
          "\"end\":\"2026-12-14T14:30:00+02:00\",\"kind\":\"off\"}],\"tomorrow\":[],"
          "\"plan_status\":\"applies\"},\"operator\":{\"id\":\"cek-dnipro\",\"name_uk\":\"CEK\","
          "\"name_en\":\"CEK\",\"groups\":12,\"groups_off\":8,"
          "\"updated_at\":\"2026-12-14T01:05:59.209044Z\",\"stale\":false},\"rev\":70496}";
  return text;
}

// Read the answer as the panel does, five seconds after it was made.
bool read(const std::string& text, PowerSnapshot& out) {
  const PowerSummary summary{kRev, kAt, true, kNanos};
  return spanGroup(text.data(), text.size(), "cek-dnipro", "1.1", kAt + 5, summary, out);
}

// The title of the power card for a snapshot at `now`.
PowerTitle title(const PowerSnapshot& s, int64_t now) {
  const auto state = powerView(s, now, true);
  const auto b = state == PowerViewState::Reported ? nextDisplayPowerBoundary(s, now, true)
                                                   : PowerBoundary{};
  return powerTitle(&s, state, now, b);
}

int testSpanBounds() {
  int failed = 0;
  Stamp stamp;
  const char value[] = "2026-12-14T03:10:33.506354275+02:00";
  bool rejected = true;
  for (size_t n = 0; n < sizeof(value) - 1; ++n)
    rejected &= !parseStamp(value, value + n, stamp);
  failed += check("reject all truncated timestamps", rejected);
  failed += check("accept exact offset span", parseStamp(value, value + sizeof(value) - 1, stamp)
                  && stamp.epoch == kAt && stamp.nanos == kNanos);
  const char utc[] = "\"2026-12-14T01:10:33Z\"tail";
  failed += check("UTC span resets fraction and offset", spanStamp({utc, utc + 22}, stamp)
                  && stamp.epoch == kAt && !stamp.fractional && !stamp.nanos && !stamp.offset);
  const char extra[] = "2026-12-14T01:10:33Z\\0x";
  failed += check("reject embedded NUL", !parseStamp(extra, extra + sizeof(extra) - 1, stamp));
  PowerSnapshot s;
  for (const char* key : {"cek-dnipro:1", "cek-dnipro:1.1x", "cek-dnipro/1.1",
                          "cek-dnipro:1.2", "cek-dniprX:1.1"}) {
    auto text = answer("planned", true);
    text.replace(text.find("cek-dnipro:1.1"), std::strlen("cek-dnipro:1.1"), key);
    failed += check(key, !read(text, s));
  }
  return failed;
}

int testPlanned() {
  int failed = 0;
  PowerSnapshot s;
  failed += check("planned answer is read", read(answer("planned", true), s));
  failed += check("planned: not an emergency", !s.emergency && !powerEmergency(s, kAt + 5, true));
  failed += check("planned: restore time is kept", s.restoreAt == 1797213600LL);
  // The outage runs to 04:00 and the plan says nothing about 04:00-07:30.
  failed += check("planned: countdown to the plan end",
                  title(s, kAt + 5) == PowerTitle::CountdownPlanEnd);
  return failed;
}

int testEmergency() {
  int failed = 0;
  PowerSnapshot s;
  failed += check("emergency answer is read", read(answer("emergency", true), s));
  failed += check("emergency is seen", s.emergency && powerEmergency(s, kAt + 5, true));
  failed += check("the plan is not in force", powerView(s, kAt + 5, true) == PowerViewState::Unknown);
  failed += check("restore at 04:00 Kyiv", powerRestoreMinute(s, kAt + 5) == 240);
  failed += check("title: emergency until", title(s, kAt + 5) == PowerTitle::EmergencyUntil);
  // 04:00 Kyiv has passed: the time is not shown any more.
  failed += check("passed restore time is dropped", powerRestoreMinute(s, 1797213600LL) == -1);
  failed += check("no emergency without network", !powerEmergency(s, kAt + 5, false));
  failed += check("no emergency from old data", !powerEmergency(s, kAt + 2701, true));
  return failed;
}

int testEmergencyNoTime() {
  int failed = 0;
  PowerSnapshot s;
  failed += check("answer without restore_at is read", read(answer("emergency", false), s));
  failed += check("no restore time", s.restoreAt == 0 && powerRestoreMinute(s, kAt + 5) == -1);
  failed += check("title: emergency", title(s, kAt + 5) == PowerTitle::Emergency);
  PowerSnapshot local;
  failed += check("local outage answer is read", read(answer("local", true), local));
  failed += check("local outage: no emergency, the plan is unsure",
                  !local.emergency && title(local, kAt + 5) == PowerTitle::Unsure);
  return failed;
}

}  // namespace

int main() {
  const int failed = testSpanBounds() + testPlanned() + testEmergency() + testEmergencyNoTime();
  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
