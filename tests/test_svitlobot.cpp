// Tries the SvitloBot rules (src/MiniSvitlobot.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_svitlobot.cpp -o /tmp/test_svitlobot
//   /tmp/test_svitlobot
//
// Checks the key and the request addresses, when the Shelly checks mean
// "no power", and when the panel pings or sends "no power". Every check
// prints PASS or FAIL; the program ends with 1 when any check failed.
#include <cstdio>
#include <cstring>
#include "MiniSvitlobot.h"

using namespace uspmini;

namespace {
constexpr uint32_t kOffMs = 120000;   // the default "no power" delay

// Prints one check and gives 1 when it failed.
int check(const char* name, bool ok) {
  std::printf("%-46s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// Channel keys: allowed characters and length.
int testKeys() {
  int failed = 0;
  failed += check("key: letters, digits, - and _", validSvitlobotKey("aB3-_x9"));
  failed += check("key: too short", !validSvitlobotKey("abc"));
  failed += check("key: 32 characters", validSvitlobotKey(
      "abcdefghijklmnopqrstuvwxyz012345"));
  failed += check("key: 33 characters", !validSvitlobotKey(
      "abcdefghijklmnopqrstuvwxyz0123456"));
  failed += check("key: no & (it would break the address)",
                  !validSvitlobotKey("abcd&x=1"));
  failed += check("key: no space", !validSvitlobotKey("abcd efg"));
  failed += check("key: missing", !validSvitlobotKey(nullptr));
  return failed;
}

// Request addresses and the labels of FAQ 44.
int testUrls() {
  int failed = 0;
  char url[200];
  const bool ping = svitlobotUrl("KEY123", false, 0xabcdef, "SmallTV-Ultra",
                                 "0.5.1", url, sizeof(url));
  failed += check("ping address", ping && !strcmp(url,
      "http://api.svitlobot.in.ua/channelPing?channel_key=KEY123"
      "&device=e-00abcdef&model=SmallTV-Ultra&app=USP%20Mini%200.5.1"));
  const bool off = svitlobotUrl("KEY123", true, 1, "SDC2", "0.5.1",
                                url, sizeof(url));
  failed += check("no power address", off && !strcmp(url,
      "http://api.svitlobot.in.ua/channelPingOff?channel_key=KEY123"));
  failed += check("address too long for the buffer",
                  !svitlobotUrl("KEY123", true, 1, "SDC2", "0.5.1", url, 40));
  return failed;
}

// "No power" needs the delay and 3 failed checks, never before a first good one.
int testMains() {
  int failed = 0;
  MainsWatch w;
  failed += check("mains: unknown at the start", w.state(0, kOffMs) == Mains::Unknown);
  w.note(false, 15000);
  w.note(false, 30000);
  w.note(false, 200000);
  failed += check("mains: never off before a good check",
                  w.state(200000, kOffMs) == Mains::Unknown);
  w.note(true, 300000);
  failed += check("mains: on after a good check", w.state(300000, kOffMs) == Mains::On);
  w.note(false, 315000);
  w.note(false, 330000);
  w.note(false, 345000);
  failed += check("mains: 3 failures, 45 s: still on",
                  w.state(345000, kOffMs) == Mains::On);
  failed += check("mains: off after 120 s", w.state(420000, kOffMs) == Mains::Off);
  MainsWatch slow;   // the panel was busy: only 2 checks in the whole time
  slow.note(true, 0);
  slow.note(false, 100000);
  slow.note(false, 200000);
  failed += check("mains: 2 failures only: still on",
                  slow.state(300000, kOffMs) == Mains::On);
  w.note(true, 500000);
  failed += check("mains: on again after one good check",
                  w.state(500000, kOffMs) == Mains::On);
  w.reset();
  failed += check("mains: unknown after reset", w.state(500000, kOffMs) == Mains::Unknown);
  return failed;
}

// Pings every minute; one "no power" per outage; a ping at once when back.
int testSender() {
  int failed = 0;
  SvitlobotSender s;
  failed += check("send: nothing while unknown",
                  s.due(Mains::Unknown, 0) == SvitlobotSend::None);
  failed += check("send: first ping at once", s.due(Mains::On, 0) == SvitlobotSend::Ping);
  s.sent(SvitlobotSend::Ping, true, 0);
  failed += check("send: no ping after 30 s", s.due(Mains::On, 30000) == SvitlobotSend::None);
  failed += check("send: ping after 60 s", s.due(Mains::On, 60000) == SvitlobotSend::Ping);
  failed += check("send: no power at once",
                  s.due(Mains::Off, 10000) == SvitlobotSend::PingOff);
  s.sent(SvitlobotSend::PingOff, false, 10000);
  failed += check("send: failed no power waits a minute",
                  s.due(Mains::Off, 40000) == SvitlobotSend::None);
  failed += check("send: failed no power is repeated",
                  s.due(Mains::Off, 70000) == SvitlobotSend::PingOff);
  s.sent(SvitlobotSend::PingOff, true, 70000);
  failed += check("send: no power only once",
                  s.due(Mains::Off, 900000) == SvitlobotSend::None);
  failed += check("send: ping at once when power is back",
                  s.due(Mains::On, 75000) == SvitlobotSend::Ping);
  s.sent(SvitlobotSend::Ping, true, 75000);
  // Two requests at 70 s and 75 s: a third waits until 115 s (the limit of
  // 2 in 45 s), even for a change of the state.
  failed += check("send: limit of 2 in 45 s also for a change",
                  s.due(Mains::Off, 80000) == SvitlobotSend::None);
  failed += check("send: next outage gets its own no power",
                  s.due(Mains::Off, 115000) == SvitlobotSend::PingOff);
  failed += check("mode: 4 modes, 0..3", validSvitlobotMode(3) && !validSvitlobotMode(4));
  failed += check("send: millis() wrap", [] {
    SvitlobotSender w;
    w.sent(SvitlobotSend::Ping, true, 0xFFFFF000u);
    return w.due(Mains::On, 0xFFFFF000u + kSvitlobotPingMs) == SvitlobotSend::Ping;
  }());
  return failed;
}
}  // namespace

// Review USP-026 and USP-032: old checks, pauses, limits and "slow down".
int testReview() {
  int failed = 0;
  MainsWatch w;
  w.note(true, 0);
  failed += check("mains: on right after a good check", w.state(60000, kOffMs) == Mains::On);
  failed += check("mains: unknown when checks stop",
                  w.state(kMainsStaleMs, kOffMs) == Mains::Unknown);
  w.note(false, 100000);
  w.note(false, 115000);
  w.note(false, 400000);   // after a pause of almost 5 minutes
  failed += check("mains: a pause starts the failures anew",
                  w.state(400000, kOffMs) == Mains::On);
  w.note(false, 415000);
  w.note(false, 430000);
  failed += check("mains: off after 3 failures in a row",
                  w.state(430000, kOffMs) == Mains::Off);
  SvitlobotSender s;
  s.sent(SvitlobotSend::Ping, false, 0, 429);
  failed += check("send: after 429 wait a minute",
                  s.due(Mains::Off, 30000) == SvitlobotSend::None);
  failed += check("send: after 429 and a minute",
                  s.due(Mains::Off, 60000) == SvitlobotSend::PingOff);
  s.sent(SvitlobotSend::PingOff, false, 60000);
  s.sent(SvitlobotSend::Ping, true, 70000);   // 2 requests in 10 s
  s.reset(true);
  failed += check("send: same key keeps the limit",
                  s.due(Mains::Off, 80000) == SvitlobotSend::None);
  s.reset();
  failed += check("send: new key starts afresh",
                  s.due(Mains::Off, 80000) == SvitlobotSend::PingOff);
  return failed;
}

// True when formatMainsLength() writes `expected` for `minutes`.
bool lengthIs(uint32_t minutes, const char* expected) {
  char text[24];
  formatMainsLength(text, sizeof(text), minutes, "H", "MIN");
  return !strcmp(text, expected);
}

// Since when the mains is on or off (the line on the SvitloBot screen).
int testSince() {
  int failed = 0;
  MainsSince since;
  failed += check("since: nothing known at the start", since.minutes() == 0 && !since.exact());
  since.update(Mains::On, 1000);
  since.update(Mains::On, 1000 + 5 * 60000u + 59000u);
  failed += check("since: five whole minutes on", since.minutes() == 5);
  failed += check("since: first state is not exact", !since.exact());
  since.update(Mains::Off, 400000);
  failed += check("since: a seen change starts from zero", since.minutes() == 0 && since.exact());
  since.update(Mains::Off, 400000 + 192 * 60000u);
  failed += check("since: 3 h 12 min off", since.minutes() == 192);
  since.update(Mains::Unknown, 400000 + 193 * 60000u);
  since.update(Mains::On, 400000 + 194 * 60000u);
  failed += check("since: after a pause the length is not exact",
                  since.minutes() == 0 && !since.exact());
  // millis() starts from zero again: the minutes keep growing.
  MainsSince wrap;
  wrap.update(Mains::On, 0xFFFFFFFFu - 30000u);
  wrap.update(Mains::On, 40000u);
  wrap.update(Mains::On, 40000u + 60000u);
  failed += check("since: millis() overflow", wrap.minutes() == 2);
  failed += check("length: minutes only", lengthIs(12, "12 MIN"));
  failed += check("length: hours and minutes", lengthIs(192, "3 H 12 MIN"));
  failed += check("length: days as hours", lengthIs(3000, "50 H 0 MIN"));
  return failed;
}

// True when formatShortAge() writes `expected` for `sec` seconds.
bool ageIs(uint32_t sec, const char* expected) {
  static const char* const kWords[3] = {"S", "MIN", "H"};
  char text[24];
  formatShortAge(text, sizeof(text), sec, kWords);
  return !strcmp(text, expected);
}

// The diagnostics: last check of the mains source, last report taken by
// the service and the failed reports in a row (Shelly / SvitloBot screens
// and /api/status).
int testDiagnostics() {
  int failed = 0;
  MainsWatch watch;
  failed += check("diag: no check at the start", !watch.checked());
  watch.note(false, 5000);
  failed += check("diag: a failed check counts as a check",
                  watch.checked() && watch.checkAt() == 5000);
  watch.note(true, 20000);
  failed += check("diag: time of the last check", watch.checkAt() == 20000);
  watch.reset();
  failed += check("diag: reset forgets the check", !watch.checked());

  SvitlobotSender s;
  failed += check("diag: nothing taken at the start", !s.accepted() && s.fails() == 0);
  s.sent(SvitlobotSend::Ping, false, 1000, -1);
  s.sent(SvitlobotSend::Ping, false, 61000, 500);
  failed += check("diag: two failed reports in a row", !s.accepted() && s.fails() == 2);
  s.sent(SvitlobotSend::Ping, true, 121000, 200);
  failed += check("diag: a taken report clears the failures",
                  s.accepted() && s.acceptedAt() == 121000 && s.fails() == 0);
  s.sent(SvitlobotSend::Ping, false, 181000, 429);
  failed += check("diag: the last taken report stays after a failure",
                  s.accepted() && s.acceptedAt() == 121000 && s.fails() == 1);
  s.reset(true);
  failed += check("diag: saving the same key keeps the diagnostics",
                  s.accepted() && s.acceptedAt() == 121000 && s.fails() == 1);
  s.reset(false);
  failed += check("diag: another key starts afresh", !s.accepted() && s.fails() == 0);
  SvitlobotSender many;
  for (int i = 0; i < 300; ++i) many.sent(SvitlobotSend::Ping, false, uint32_t(i) * 60000u);
  failed += check("diag: failures stop at 255", many.fails() == 255);

  failed += check("age: seconds", ageIs(12, "12 S"));
  failed += check("age: 59 seconds", ageIs(59, "59 S"));
  failed += check("age: whole minutes", ageIs(150, "2 MIN"));
  failed += check("age: whole hours", ageIs(7300, "2 H"));
  failed += check("age: a long time", ageIs(400000, "111 H"));
  return failed;
}

int main() {
  const int failed = testKeys() + testUrls() + testMains() + testSender() +
                     testReview() + testSince() + testDiagnostics();
  std::printf("%s: %d failed\n", failed ? "FAILED" : "ALL PASSED", failed);
  return failed ? 1 : 0;
}
