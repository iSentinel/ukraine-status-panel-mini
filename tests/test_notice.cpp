// Short messages over MQTT (issue 108, phase 3): reading the JSON text,
// telling a message from screen values, and the key of "the same message"
// (src/MiniNotice.h). Which message is shown when: test_notice_queue.cpp.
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
  check("without priority: normal, without ttl: 5 minutes",
        n.priority == NoticePriority::Normal && n.ttl == 300);
  check("high priority and a ttl",
        read("{\"notice\":\"a\",\"priority\":\"high\",\"ttl\":60}", n, isOne) == NoticeError::None &&
        n.priority == NoticePriority::High && n.ttl == 60);
  check("low and normal priority",
        read("{\"notice\":\"a\",\"priority\":\"low\"}", n, isOne) == NoticeError::None &&
        n.priority == NoticePriority::Low &&
        read("{\"notice\":\"a\",\"priority\":\"normal\"}", n, isOne) == NoticeError::None &&
        n.priority == NoticePriority::Normal);
  check("10 and 3600 seconds are the limits of ttl",
        read("{\"notice\":\"a\",\"ttl\":10}") == NoticeError::None &&
        read("{\"notice\":\"a\",\"ttl\":3600}") == NoticeError::None);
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
      {"unknown priority", "{\"notice\":\"a\",\"priority\":\"urgent\"}", NoticeError::Priority},
      {"priority a number", "{\"notice\":\"a\",\"priority\":2}", NoticeError::Priority},
      {"ttl 9", "{\"notice\":\"a\",\"ttl\":9}", NoticeError::Ttl},
      {"ttl 3601", "{\"notice\":\"a\",\"ttl\":3601}", NoticeError::Ttl},
      {"ttl as text", "{\"notice\":\"a\",\"ttl\":\"60\"}", NoticeError::Ttl},
  };
  for (const auto& c : cases) {
    const std::string what = std::string("refused: ") + c.what;
    check(what.c_str(), read(c.text) == c.error);
  }
}

// The form of /api/notify follows the rules of the JSON message.
static void testForm() {
  Notice n;
  check("a form with every field",
        readNoticeForm({"Leak", "leak", "high", "3600", 30}, n) == NoticeError::None &&
        !strcmp(n.text, "Leak") && !strcmp(n.id, "leak") && n.sec == 30 &&
        n.priority == NoticePriority::High && n.ttl == 3600);
  check("fields left out",
        readNoticeForm({"Leak", nullptr, nullptr, nullptr, 10}, n) == NoticeError::None &&
        !n.id[0] && n.priority == NoticePriority::Normal && n.ttl == 300);
  check("the shortest ttl",
        readNoticeForm({"a", nullptr, nullptr, "10", 10}, n) == NoticeError::None && n.ttl == 10);
  for (const char* ttl : {"", "60junk", "junk", "60 ", " 60", "+60", "-60", "6.5", "1e2",
                          "9", "0", "3601", "9999", "36000", "65596", "4294967356"}) {
    const std::string what = std::string("a form refused for its ttl \"") + ttl + "\"";
    check(what.c_str(),
          readNoticeForm({"a", nullptr, nullptr, ttl, 10}, n) == NoticeError::Ttl);
  }
  check("a form refused for its priority",
        readNoticeForm({"a", nullptr, "urgent", "60", 10}, n) == NoticeError::Priority &&
        readNoticeForm({"a", nullptr, "", "60", 10}, n) == NoticeError::Priority);
  check("a form refused for its id",
        readNoticeForm({"a", "seventeen letters", nullptr, "60", 10}, n) == NoticeError::Id);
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

int main() {
  testGood();
  testNotNotice();
  testValuesWithNoticeField();
  testRefused();
  testForm();
  testKeys();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
