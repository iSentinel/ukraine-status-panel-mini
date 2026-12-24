// Short messages over MQTT (issue 108, phase 3): reading the JSON text,
// telling a message from screen values, and the duplicate and rate limit
// (src/MiniNotice.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_notice.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniNotice.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Read `text` as the MQTT code does: a message when it has "notice".
// Returns the reason of a refusal (None: taken); `isOne` says whether it
// was a message at all.
static NoticeError read(const std::string& text, Notice& out, bool& isOne) {
  JsonDocument doc;
  isOne = false;
  if (deserializeJson(doc, text) || !doc.is<JsonObjectConst>()) return NoticeError::None;
  isOne = isNotice(doc.as<JsonObjectConst>());
  return isOne ? readNotice(doc.as<JsonObjectConst>(), out) : NoticeError::None;
}
static NoticeError read(const std::string& text) {
  Notice out;
  bool isOne = false;
  return read(text, out, isOne);
}

static void testGood() {
  Notice n;
  bool isOne = false;
  check("a full message is taken",
        read("{\"notice\":\"Прання завершено\",\"sec\":15,\"id\":\"washer\"}", n, isOne) ==
            NoticeError::None && isOne);
  check("its text, time and name",
        !strcmp(n.text, "Прання завершено") && n.sec == 15 && !strcmp(n.id, "washer"));
  check("without sec: 10 s, without id: none",
        read("{\"notice\":\"Hi\"}", n, isOne) == NoticeError::None && n.sec == 10 && !n.id[0]);
  check("96 bytes of text are taken",
        read("{\"notice\":\"" + std::string(96, 'a') + "\"}") == NoticeError::None);
  check("3 and 60 seconds are the limits",
        read("{\"notice\":\"a\",\"sec\":3}") == NoticeError::None &&
        read("{\"notice\":\"a\",\"sec\":60}") == NoticeError::None);
}

static void testNotNotice() {
  Notice n;
  bool isOne = true;
  read("{\"title\":\"UPS\",\"items\":[{\"name\":\"Battery\",\"v\":92}]}", n, isOne);
  check("screen values are not a message", !isOne);
  read("{\"title\":\"notice\",\"items\":[{\"name\":\"notice\",\"v\":1}]}", n, isOne);
  check("the word \"notice\" in a value is not a message", !isOne);
  read("{\"notice\":null}", n, isOne);
  check("\"notice\":null is a message (and refused below)", isOne);
  // Values with an extra "notice" field: before messages existed the
  // values ignored it, so they must stay values (review of PR 154).
  read("{\"title\":\"UPS\",\"items\":[{\"name\":\"Battery\",\"v\":92}],"
       "\"notice\":\"Battery low\"}", n, isOne);
  check("values with a \"notice\" field stay values", !isOne);
  read("{\"title\":\"UPS\",\"items\":[{\"name\":\"Battery\",\"v\":92}],\"notice\":null}",
       n, isOne);
  check("values with \"notice\":null stay values", !isOne);
  read("{\"notice\":\"a\",\"items\":5}", n, isOne);
  check("any \"items\" makes it values (refused there if wrong)", !isOne);
}

// The values path reads the same object the message check looked at:
// values with a "notice" field are taken whole (src/MiniWidget.h).
static void testValuesWithNoticeField() {
  JsonDocument doc;
  const std::string text = "{\"title\":\"UPS\",\"items\":[{\"name\":\"Battery\",\"v\":92}],"
                           "\"notice\":\"Battery low\"}";
  check("read once", readWidgetJson(doc, text.c_str(), text.size()) == WidgetError::None);
  WidgetStore store;
  check("taken as values from the object read once",
        !isNotice(doc.as<JsonObjectConst>()) &&
        store.put(doc.as<JsonObjectConst>(), 1000) == WidgetError::None &&
        !strcmp(store.fresh(1000)->items[0].value, "92"));
}

static void testRefused() {
  struct { const char* what; std::string text; NoticeError error; } cases[] = {
      {"empty text", "{\"notice\":\"\"}", NoticeError::Text},
      {"null text", "{\"notice\":null}", NoticeError::Text},
      {"text a number", "{\"notice\":5}", NoticeError::Text},
      {"97 bytes", "{\"notice\":\"" + std::string(97, 'a') + "\"}", NoticeError::Text},
      {"line break", "{\"notice\":\"a\\nb\"}", NoticeError::Text},
      {"sec 2", "{\"notice\":\"a\",\"sec\":2}", NoticeError::Sec},
      {"sec 61", "{\"notice\":\"a\",\"sec\":61}", NoticeError::Sec},
      {"sec 5.5", "{\"notice\":\"a\",\"sec\":5.5}", NoticeError::Sec},
      {"sec as text", "{\"notice\":\"a\",\"sec\":\"5\"}", NoticeError::Sec},
      {"id of 17 bytes", "{\"notice\":\"a\",\"id\":\"" + std::string(17, 'i') + "\"}",
       NoticeError::Id},
      {"id a number", "{\"notice\":\"a\",\"id\":7}", NoticeError::Id},
  };
  for (const auto& c : cases) {
    const std::string what = std::string("refused: ") + c.what;
    check(what.c_str(), read(c.text) == c.error);
  }
}

static Notice make(const char* text, const char* id = "") {
  Notice n{};
  strlcpy(n.text, text, sizeof(n.text));
  strlcpy(n.id, id, sizeof(n.id));
  n.sec = 10;
  return n;
}

static void testKeys() {
  check("the same text gives the same key",
        noticeKey(make("Door open")) == noticeKey(make("Door open")));
  check("another text gives another key",
        noticeKey(make("Door open")) != noticeKey(make("Door closed")));
  check("with an id the text does not count",
        noticeKey(make("Door open 1", "door")) == noticeKey(make("Door open 2", "door")));
  check("the id \"door\" is not the text \"door\"",
        noticeKey(make("other", "door")) != noticeKey(make("door")));
  check("different ids give different keys",
        noticeKey(make("Same", "a")) != noticeKey(make("Same", "b")));
}

// Show `key` at `now` when the gate lets it; returns the gate's answer.
static NoticeError offer(NoticeGate& gate, uint32_t key, uint32_t now) {
  const NoticeError answer = gate.check(key, now);
  if (answer == NoticeError::None) gate.shown(key, now);
  return answer;
}

static void testGate() {
  NoticeGate gate;
  check("the first message is shown", offer(gate, 1, 1000) == NoticeError::None);
  check("the same one again is a repeat", offer(gate, 1, 30000) == NoticeError::Repeat);
  check("another one within 10 s is too soon", offer(gate, 2, 10999) == NoticeError::TooSoon);
  check("another one after 10 s is shown", offer(gate, 2, 11000) == NoticeError::None);
  check("the first one is no longer the last: shown again",
        offer(gate, 1, 21000) == NoticeError::None);
  check("the same one 5 min later is shown again",
        offer(gate, 1, 21000 + kNoticeRepeatMs) == NoticeError::None);
  NoticeGate unused;
  check("a refused message does not count as shown",
        unused.check(3, 0) == NoticeError::None && unused.check(4, 1) == NoticeError::None);
}

// A message shown just before millis() starts again from 0.
static void testMillisWrap() {
  NoticeGate gate;
  offer(gate, 1, 0xFFFFF000u);
  check("too soon across the wrap", offer(gate, 2, 0x00000100u) == NoticeError::TooSoon);
  check("repeat across the wrap", offer(gate, 1, 0x00001000u) == NoticeError::Repeat);
  check("after 10 s across the wrap another one is shown",
        offer(gate, 2, 0xFFFFF000u + kNoticeGapMs) == NoticeError::None);
  // After 49.7 days the same time comes back: forget() runs often, so the
  // old message is not compared with it.
  NoticeGate old;
  offer(old, 1, 1000);
  old.forget(1000 + kNoticeRepeatMs);
  check("forgotten after five minutes, also when millis() comes round again",
        offer(old, 1, 1000) == NoticeError::None);
}

int main() {
  testGood();
  testNotNotice();
  testValuesWithNoticeField();
  testRefused();
  testKeys();
  testGate();
  testMillisWrap();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
