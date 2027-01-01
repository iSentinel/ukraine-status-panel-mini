// Host test of src/MiniLinkWatch.h: times in which the connection works only
// partly are counted, and nothing else is (issues #431 and #436).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

static size_t hostStrlcpy(char* dst, const char* src, size_t cap) {
  const size_t len = std::strlen(src);
  if (cap) {
    const size_t n = len < cap - 1 ? len : cap - 1;
    std::memcpy(dst, src, n);
    dst[n] = 0;
  }
  return len;
}
#define strlcpy hostStrlcpy
#include "StatusJson.h"
#undef strlcpy
#include "DeadLinkRecovery.h"
#include "MiniAlertSource.h"
#include "MiniLinkWatch.h"

using uspmini::DeadLinkRecovery;
using uspmini::linkAnswer;
using uspmini::LinkAnswer;
using uspmini::LinkState;
using uspmini::LinkWatch;
using uspmini::LinkWay;

namespace {
constexpr LinkAnswer kGood = LinkAnswer::Good, kFailed = LinkAnswer::Failed;
constexpr LinkWay kAlert = LinkWay::Alert, kNet = LinkWay::Internet, kHome = LinkWay::Home;

// Collects what the status writer sends.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};
std::string statusOf(const LinkWatch& link, uint32_t uptime, uint32_t now) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::writeLinkWatch(out, link, uptime, now);
  out.flush();
  return sink.body;
}

// What the end of a request says.
void testAnswers() {
  assert(linkAnswer(200, 0, false) == kGood);
  assert(linkAnswer(503, 0, false) == kGood);    // the server did answer
  assert(linkAnswer(-1, 0, false) == kFailed);   // no connection
  assert(linkAnswer(200, 0, true) == kFailed);   // broke off in the middle
  assert(linkAnswer(-1, 62, false) == LinkAnswer::None);   // its certificate was refused
  assert(linkAnswer(0, 0, false) == LinkAnswer::None);     // not sent
  assert(linkAnswer(0, 0, true) == LinkAnswer::None);      // not sent, and its time is over
}

// The measured burst of 28 December, 10:07 to 10:17: 6 of 44 checks went
// unanswered, hardly two in a row, other servers did answer, and the Shelly
// failed now and then. Times in seconds.
void testBurst() {
  LinkWatch link;
  link.note(kHome, kGood, 0);
  const uint32_t missed[] = {50, 240, 280, 550, 580, 620};
  const uint32_t homeFailed[] = {260, 440, 560, 610};
  for (uint32_t at = 10; at <= 700; at += 10) {
    bool lost = false, home = true;
    for (uint32_t t : missed) lost |= t == at;
    for (uint32_t t : homeFailed) home &= t != at;
    link.note(kAlert, lost ? kFailed : kGood, at * 1000);
    link.note(kNet, kGood, at * 1000 + 1);
    link.note(kHome, home ? kGood : kFailed, at * 1000 + 2);
    assert(at >= 50 || link.state(at * 1000) == LinkState::Healthy);
    if (at == 250) assert(link.state(250000) == LinkState::Suspect);
    if (at == 260) assert(link.state(260000) == LinkState::Degraded);
  }
  assert(link.times() == 1 && link.degraded() == 1 && link.longestMs() == 580000);
  assert(statusOf(link, 700, 700000) ==
         ",\"miniLink\":{\"state\":\"degraded\",\"times\":1,\"degraded\":1,"
         "\"joins\":0,\"joinsRefused\":0,\"longestMs\":580000,\"last\":{\"at\":50,\"ms\":580000,\"checks\":6,"
         "\"internet\":0,\"home\":4}}");
  assert(link.state(919999) == LinkState::Degraded);
  assert(link.state(920000) == LinkState::Healthy);   // 5 minutes after the last one
  assert(link.last().ms == 580000);
}

// Nothing is answered for 10 minutes. The home network works (no Internet),
// or the Shelly has no power (the alert server is down). Never Degraded.
void testOtherReasons() {
  LinkWatch wan;
  LinkWatch server;
  assert(statusOf(wan, 0, 0).empty());
  for (uint32_t now = 1000; now < 600000; now += 10000) {
    wan.note(kAlert, kFailed, now);
    wan.note(kNet, kFailed, now + 1000);
    wan.note(kHome, kGood, now + 2000);
    server.note(kHome, kFailed, now);
    server.note(kAlert, kFailed, now + 1000);
    server.note(kNet, kGood, now + 2000);
  }
  assert(wan.state(600000) == LinkState::Suspect && wan.degraded() == 0);
  assert(server.state(600000) == LinkState::Suspect && server.degraded() == 0);
  assert(wan.times() == 1 && wan.last().checks == 60 && wan.last().internet == 60);
  // No answer yet: no length.
  assert(statusOf(wan, 600, 600000).find("\"at\":1,\"checks\":60") != std::string::npos);
}

// Single lost checks far apart are bad times of their own. Requests that say
// nothing change nothing. A new alert place ends a bad time without a length.
void testSingleLosses() {
  LinkWatch link;
  link.note(kHome, kGood, 0);
  for (uint32_t start = 1000; start < 5000000; start += 1000000) {
    link.note(kAlert, kFailed, start);
    link.note(kAlert, LinkAnswer::None, start + 3000);
    link.note(kHome, kFailed, start + 4000);
    link.note(kHome, kGood, start + 4500);
    link.note(kAlert, kGood, start + 5000);
    assert(link.state(start + 5000) == LinkState::Suspect && link.last().home == 1);
    link.note(kAlert, kGood, start + 400000);
    assert(link.state(start + 400000) == LinkState::Healthy);
  }
  assert(link.times() == 5 && link.degraded() == 0 && link.longestMs() == 5000);
  link.note(kAlert, kFailed, 6000000);
  link.forget();
  link.note(kAlert, kGood, 6500000);
  assert(link.times() == 6 && link.longestMs() == 5000 && link.last().ms == 0);
}

// No alert check runs for a while, for example without memory: what the
// Shelly does more than 5 minutes after the last unanswered check does not
// belong to that bad time. The length waits for the next answer.
void testQuietTimeWithoutChecks() {
  LinkWatch link;
  link.note(kAlert, kFailed, 1000);
  link.note(kAlert, kGood, 11000);
  assert(link.last().ms == 10000);
  link.note(kAlert, kFailed, 21000);
  assert(link.last().ms == 0 && link.longestMs() == 10000);
  link.note(kAlert, kGood, 31000);
  assert(link.last().ms == 30000 && link.longestMs() == 30000);
  link.note(kHome, kGood, 310000);
  link.note(kHome, kFailed, 331000);
  assert(link.state(331000) == LinkState::Healthy);
  assert(link.degraded() == 0 && link.last().home == 0);
  link.note(kAlert, kFailed, 340000);
  assert(link.times() == 2 && link.last().checks == 1);
}

// A panel with the record and the recovery together, as Net.cpp uses them.
// Its Wi-Fi library says `accept` to a new join.
struct Panel {
  LinkWatch link;
  DeadLinkRecovery recovery;
  bool accept = true;

  // One alert check at `now`. True when the panel joined again after it.
  // `servers`: all of the place, `asked`: the one of this check.
  bool check(LinkAnswer answer, uint32_t now, uint8_t servers = 1, uint8_t asked = 1) {
    link.asks(asked);
    link.note(kAlert, answer, now);
    if (!link.wantsJoin(now, servers) || !recovery.mayRejoin(now)) return false;
    recovery.joining(now);
    link.joined(accept);
    return true;
  }
  bool miss(uint32_t now) { return check(kFailed, now); }
  void good(uint32_t now) { assert(!check(kGood, now)); }
};

// The first join comes after 10 minutes without any answer.
// A server that is down for an hour costs one join.
void testOneJoin() {
  Panel panel;
  assert(!panel.miss(1000));
  panel.good(11000);
  for (uint32_t now = 21000; now < 621000; now += 10000) assert(!panel.miss(now));
  assert(panel.miss(621000) && panel.link.joins() == 1);
  for (uint32_t now = 631000; now < 3600000; now += 10000) assert(!panel.miss(now));
  panel.good(3600000);
  for (uint32_t now = 4000000; now < 4600000; now += 10000) assert(!panel.miss(now));
  assert(panel.miss(4600000));   // a new bad time counts from its start
  assert(panel.link.joins() == 2 && panel.link.times() == 2);
}

// The measured bad times ended by themselves within 9 minutes: no join, also
// when hardly any check is answered. One answer starts the 10 minutes again.
void testNoJoinInAPassingTrouble(uint32_t start) {
  Panel panel;
  for (uint32_t s = 0; s < 540; s += 10) assert(!panel.miss(start + s * 1000));
  panel.good(start + 540000);
  for (uint32_t s = 550; s < 1150; s += 10) assert(!panel.miss(start + s * 1000));
  panel.good(start + 1150000);
  assert(panel.link.joins() == 0 && panel.link.times() == 1);
}

// Another alert place starts a new bad time and its own 10 minutes.
void testNewPlaceCountsAgain(uint32_t start) {
  Panel panel;
  for (uint32_t s = 0; s < 300; s += 10) assert(!panel.miss(start + s * 1000));
  panel.link.forget();
  for (uint32_t s = 300; s < 900; s += 10) assert(!panel.miss(start + s * 1000));
  assert(panel.miss(start + 900000));
  assert(panel.link.times() == 2 && panel.link.joins() == 1);
}

// Not within 5 minutes of a join by the recovery of a dead connection, and
// none is asked for while that recovery runs.
void testPauseAfterOtherJoins(uint32_t start) {
  Panel panel;
  for (uint32_t s = 0; s < 500; s += 10) assert(!panel.miss(start + s * 1000));
  assert(panel.recovery.step(start + 500000, true, true, 30000) == uspmini::DeadLinkStep::Rejoin);
  panel.recovery.joining(start + 500000);
  panel.recovery.rejoined(true);
  assert(!panel.miss(start + 600000) && panel.link.joins() == 0);
  panel.recovery.online(start + 612000);
  assert(!panel.miss(start + 620000) && !panel.miss(start + 911999));
  assert(panel.miss(start + 912000));   // not lost, only later
}

// The Wi-Fi library refuses: counted apart, and the same pause.
void testRefusedJoin() {
  Panel panel;
  panel.accept = false;
  for (uint32_t now = 1000; now < 601000; now += 10000) assert(!panel.miss(now));
  assert(panel.miss(601000));
  assert(panel.link.joins() == 0 && panel.link.refusedJoins() == 1);
  for (uint32_t now = 611000; now < 1800000; now += 10000) assert(!panel.miss(now));
}

// A region with its two servers, checked for an hour as the panel does it.
// Each check takes 10 s without an answer and 100 ms with one. After every
// other failure of siren.pp.ua `unsent` checks of NEPTUN are not sent for
// lack of memory.
void checkRegion(Panel& panel, uint32_t now, bool sirenWorks, bool neptunWorks,
                 unsigned unsent = 0) {
  using uspmini::AlertServer;
  uspmini::AlertSource source;
  source.reset(AlertServer::Siren, AlertServer::Neptun);
  unsigned failures = 0, left = 0;
  for (const uint32_t start = now; now - start < 3600000;) {
    if (!source.ready(now)) { now += 1000; continue; }
    const AlertServer server = source.choose(now);
    const bool siren = server == AlertServer::Siren;
    if (!siren && left) {
      --left;
      panel.check(LinkAnswer::None, now, source.servers(), serverBit(server));
      now += source.finish({false, 0, true}, now, 3000);
      continue;
    }
    const bool ok = siren ? sirenWorks : neptunWorks;
    now += ok ? 100 : 10000;
    panel.check(ok ? kGood : kFailed, now, source.servers(), serverBit(server));
    now += source.finish({ok, ok ? 200 : -1}, now, 10000);
    if (siren && !ok && ++failures % 2) left = unsent;
  }
}

// One server of a region is down: its checks go unanswered every 2 minutes,
// the other server answers, and the panel stays on the network. When both
// are silent, it joins again, once.
void testOneServerOfTwo(uint32_t start) {
  Panel panel;
  panel.recovery.online(start - 600000);
  checkRegion(panel, start, false, true);
  assert(panel.link.last().checks > 10 && panel.link.joins() == 0);
  checkRegion(panel, start + 3600000, true, false);
  // Also when no check of the other server was sent between two of siren.pp.ua.
  checkRegion(panel, start + 7200000, false, true, 2);
  assert(panel.link.last().checks > 10 && panel.link.joins() == 0);
  checkRegion(panel, start + 10800000, false, false);
  assert(panel.link.joins() == 1);
}

// millis() starts again from 0 in the middle of a bad time.
void testWrap() {
  LinkWatch link;
  link.note(kAlert, kFailed, 0xffffffffu - 999);
  link.note(kAlert, kGood, 4000);
  assert(link.last().ms == 5000 && link.longestMs() == 5000);
  assert(statusOf(link, 4294973, 6000).find("\"at\":4294966,\"ms\":5000") != std::string::npos);
  link.note(kAlert, kFailed, 100000);
  assert(link.times() == 1 && link.last().checks == 2);
}
}  // namespace

int main() {
  testAnswers();
  testBurst();
  testOtherReasons();
  testSingleLosses();
  testQuietTimeWithoutChecks();
  testOneJoin();
  for (uint32_t start : {0u, UINT32_MAX - 15000, UINT32_MAX - 100000}) {
    testNoJoinInAPassingTrouble(start);
    testNewPlaceCountsAgain(start);
    testPauseAfterOtherJoins(start);
    testOneServerOfTwo(start);
  }
  testRefusedJoin();
  testWrap();
  std::puts("link watch: ok");
}
