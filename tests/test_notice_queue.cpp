// The waiting line of the short messages (src/MiniNoticeQueue.h): order,
// limits, lifetime, repeats and giving way to alerts.
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_notice_queue.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniNoticeQueue.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

constexpr NoticePriority Low = NoticePriority::Low;
constexpr NoticePriority Normal = NoticePriority::Normal;
constexpr NoticePriority High = NoticePriority::High;

// A panel with only the waiting line: a clock that moves in steps of
// 100 ms, as often as the screen is updated.
struct Panel {
  NoticeQueue line;
  uint32_t now = 1000;
  bool busy = false;       // an alert, the test alert or a direct message
  std::string shown;       // the texts put on the screen, "a b c"

  NoticeError send(const char* text, NoticePriority priority = Normal, uint16_t ttl = 300,
                   const char* id = "", uint8_t sec = 10) {
    Notice n{};
    snprintf(n.text, sizeof(n.text), "%s", text);
    snprintf(n.id, sizeof(n.id), "%s", id);
    n.sec = sec;
    n.priority = priority;
    n.ttl = ttl;
    return line.add(n, now);
  }
  bool sent(const char* text, NoticePriority priority = Normal, uint16_t ttl = 300) {
    return send(text, priority, ttl) == NoticeError::None;
  }
  void update() {
    if (const NoticeQueue::Item* item = line.step(now, busy))
      shown += (shown.empty() ? "" : " ") + std::string(item->text);
  }
  void run(uint32_t ms) {
    update();
    for (uint32_t t = 0; t < ms; t += 100) {
      now += 100;
      update();
    }
  }
};

static void testOrder() {
  Panel p;
  check("nothing sent, nothing shown", (p.run(1000), p.shown.empty()));
  p.sent("a");
  p.update();
  check("a message on an empty line is shown at once", p.shown == "a");
  check("four more may wait", p.sent("b", Low) && p.sent("c") && p.sent("d", High) && p.sent("e"));
  p.run(200000);
  check("the most important first, then the oldest", p.shown == "a d c e b");
  check("nothing is left and nothing was lost", !p.line.waiting() && !p.line.lost());
}

static void testPause() {
  Panel p;
  p.sent("a");
  p.sent("b");
  p.run(19900);
  check("the usual screen stays 10 s after a message", p.shown == "a");
  p.run(200);
  check("then the next one is shown", p.shown == "a b");
}

static void testHighTakesOver() {
  Panel p;
  p.sent("a");
  p.update();
  p.sent("fire", High);
  p.run(2900);
  check("a message on the screen is left there for 3 s", p.shown == "a");
  p.run(200);
  check("then a more important one takes over", p.shown == "a fire");
  p.run(60000);
  check("the first one was seen and does not come back", p.shown == "a fire");
  Panel same;
  same.send("x", High, 300, "", 60);
  same.update();
  same.sent("y", High);
  same.run(59000);
  check("an equal one waits for the end", same.shown == "x");
}

static void testFull() {
  Panel p;
  p.busy = true;
  for (const char* text : {"a", "b", "c", "d"}) p.sent(text);
  check("a fifth one of the same priority is refused", p.send("e") == NoticeError::Full);
  check("a refused one is not counted as lost", p.line.waiting() == 4 && p.line.lost() == 0);
  check("a more important one takes the last place", p.sent("fire", High));
  check("the one it pushed out is counted", p.line.waiting() == 4 && p.line.lost() == 1);
  p.busy = false;
  p.run(200000);
  check("the newest of the least important was pushed out", p.shown == "fire a b c");
}

static void testLifetime() {
  Panel p;
  p.busy = true;
  p.sent("short", Normal, 10);
  p.sent("long", Normal, 60);
  p.run(9900);
  check("before its time is over it waits", p.line.waiting() == 2);
  p.run(100);
  check("after it the message is dropped and counted",
        p.line.waiting() == 1 && p.line.lost() == 1);
  p.busy = false;
  p.run(60000);
  check("only the other one is shown", p.shown == "long");
  Panel q;
  q.send("a", Normal, 10, "", 60);
  q.run(59000);
  check("the lifetime does not cut a message on the screen",
        q.shown == "a" && q.line.lost() == 0);
}

static void testSameMessage() {
  Panel p;
  p.busy = true;
  p.send("Washer: 5 min left", Low, 300, "washer");
  p.sent("other");
  check("the same id replaces the waiting one",
        p.send("Washer: done", High, 300, "washer") == NoticeError::None &&
        p.line.waiting() == 2 && p.line.lost() == 0);
  p.busy = false;
  p.run(60000);
  check("with its new text and priority", p.shown == "Washer: done other");
  Panel q;
  q.sent("a");
  q.update();
  check("the one on the screen again is a repeat", q.send("a") == NoticeError::Repeat);
  q.run(299900);
  check("a repeat within 5 minutes", q.send("a") == NoticeError::Repeat);
  q.run(100);
  check("5 minutes later it is taken", q.sent("a"));
  Panel other;
  other.sent("a");
  other.run(20000);
  other.sent("b");
  other.run(1000);
  check("only the last one shown is remembered: \"a\" after \"b\" is taken",
        other.shown == "a b" && other.sent("a"));
  Panel full;
  full.busy = true;
  for (const char* text : {"a", "b", "c", "d"}) full.sent(text);
  check("a waiting one is replaced in a full line too",
        full.sent("b") && full.line.waiting() == 4 && full.line.lost() == 0);
}

static void testAlert() {
  Panel p;
  p.busy = true;
  check("during an alert a message is taken", p.sent("a"));
  p.run(60000);
  check("but not shown", p.shown.empty());
  p.busy = false;
  p.run(9900);
  check("the usual screen stays 10 s after the alert", p.shown.empty());
  p.run(200);
  check("then the message is shown", p.shown == "a");

  Panel q;
  q.sent("leak", High);
  q.run(2000);
  q.busy = true;
  q.run(5000);
  check("an alert after 2 s: the message waits again", q.line.waiting() == 1);
  q.busy = false;
  q.run(12000);
  check("and is shown once more", q.shown == "leak leak");
  q.run(2000);   // now seen for more than 3 s in one piece
  q.busy = true;
  q.run(1000);
  q.busy = false;
  q.run(30000);
  check("seen for longer than 3 s it does not come back", q.shown == "leak leak");
}

// A message that goes back to a full line has a place of its own.
static void testBackToFullLine() {
  Panel p;
  p.sent("first", Normal);
  p.update();
  for (const char* text : {"a", "b", "c", "d"}) p.sent(text);
  p.busy = true;
  p.update();
  check("five wait after an interruption", p.line.waiting() == 5 && !p.line.lost());
  check("the line still takes a more important one",
        p.sent("fire", High) && p.line.waiting() == 5 && p.line.lost() == 1);
  check("and refuses an equal one", p.send("e") == NoticeError::Full);
  p.busy = false;
  p.run(200000);
  check("the interrupted one keeps its place", p.shown == "first fire first a b c");
}

// Five wait, one of them is shown and an alert interrupts it, again and
// again, while more important messages arrive: never more than five.
static void testInterruptedAgain() {
  Panel p;
  p.sent("first");
  p.update();
  for (const char* text : {"a", "b", "c", "d"}) p.sent(text);
  p.busy = true;
  p.update();
  p.sent("fire", High);   // five wait: it takes the place of the last one
  check("five wait before the next turn", p.line.waiting() == 5);
  p.busy = false;
  p.run(10100);
  check("one of the five is on the screen", p.shown == "first fire" && p.line.waiting() == 4);
  p.sent("leak", High);   // four wait: the line stays full
  p.busy = true;
  p.update();
  check("the interrupted one is the fifth again", p.line.waiting() == 5);
  p.update();
  check("a longer alert changes nothing", p.line.waiting() == 5 && p.line.lost() == 2);
  p.busy = false;
  p.run(200000);
  check("all five are shown in order", p.shown == "first fire fire leak first a b");
}

// Random messages, alerts and pauses: the line keeps its limit.
static void testRandomUse() {
  Panel p;
  uint32_t random = 1;
  bool withinLimit = true;
  for (int i = 0; i < 200000; ++i) {
    random = random * 1664525u + 1013904223u;
    const uint32_t r = random >> 8;
    if (r % 5 == 0)
      p.send(("m" + std::to_string(r % 40)).c_str(), NoticePriority(r / 7 % 3),
             uint16_t(10 + r % 120), "", uint8_t(3 + r % 20));
    if (r % 11 == 0) p.busy = !p.busy;
    p.update();
    p.shown.clear();
    p.now += r % 1500;
    withinLimit = withinLimit && p.line.waiting() <= kNoticeWaitMax + 1;
  }
  check("random use never goes over the limit", withinLimit);
}

static void testFlood() {
  // A sender that offers a new high message on every update for an hour.
  Panel p;
  uint32_t covered = 0, total = 0;
  uint32_t shownAt = 0;
  for (int i = 0; i < 36000; ++i) {
    p.send(("m" + std::to_string(i)).c_str(), High, 300, "", 60);
    const size_t before = p.shown.size();
    p.update();
    if (p.shown.size() != before) shownAt = p.now;
    if (shownAt && p.now - shownAt < 60000) covered += 100;
    total += 100;
    p.now += 100;
  }
  check("a flood leaves the usual screen its share",
        total - covered >= 50 * 10000 && p.line.waiting() <= kNoticeWaitMax);
}

static void testClear() {
  Panel p;
  p.busy = true;
  p.sent("a");
  p.sent("b");
  p.line.clear();
  check("all waiting messages are dropped and counted",
        !p.line.waiting() && p.line.lost() == 2);
  check("a new one is taken after that", p.sent("c"));
}

// millis() starts again from 0 after about 49.7 days.
static void testMillisWrap() {
  Panel p;
  p.now = 0xFFFFF000u;
  p.sent("a");
  p.sent("b", Normal, 30);
  p.run(8000);
  check("a repeat across the wrap", p.send("a") == NoticeError::Repeat);
  p.run(13000);
  check("the pause and the turn across the wrap", p.shown == "a b" && !p.line.lost());
  // The same time comes back 49.7 days later: the old message is forgotten.
  p.run(kNoticeRepeatMs);
  p.now = 0xFFFFF000u;
  check("an old message is not taken for a repeat", p.sent("b"));
}

int main() {
  testOrder();
  testPause();
  testHighTakesOver();
  testFull();
  testLifetime();
  testSameMessage();
  testAlert();
  testBackToFullLine();
  testInterruptedAgain();
  testRandomUse();
  testFlood();
  testClear();
  testMillisWrap();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
