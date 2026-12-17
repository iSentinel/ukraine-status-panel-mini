// Values from a home server: the reader of the JSON text and the store
// with its freshness rules (src/MiniWidget.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_widget.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniWidget.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Read `text` into `out`; returns the reason of a refusal (None: taken).
static WidgetError parse(const std::string& text, WidgetSnapshot& out) {
  return parseWidget(text.c_str(), text.size(), out);
}
static WidgetError parse(const std::string& text) {
  WidgetSnapshot out;
  return parse(text, out);
}
// A text with one item whose value is `value` (JSON as it is written).
static std::string oneValue(const std::string& value) {
  return "{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":" + value + "}]}";
}

static void testGoodText() {
  WidgetSnapshot w;
  check("the example of the description is taken",
        parse("{\"schema\":1,\"ts\":1797350400,\"ttl\":120,\"title\":\"UPS APC\","
              "\"layout\":\"battery\",\"items\":[{\"name\":\"Battery\",\"v\":92,\"u\":\"%\"},"
              "{\"name\":\"Runtime\",\"v\":102,\"u\":\"min\"},"
              "{\"name\":\"Load\",\"v\":28.5,\"u\":\"%\"}]}", w) == WidgetError::None);
  check("title, ttl and three values",
        !strcmp(w.title, "UPS APC") && w.ttl == 120 && w.count == 3);
  check("values as they are shown",
        !strcmp(w.items[0].value, "92") && !strcmp(w.items[2].value, "28.5") &&
        !strcmp(w.items[1].unit, "min") && !strcmp(w.items[2].name, "Load"));
  check("Cyrillic names and a text value",
        parse("{\"title\":\"Дім\",\"items\":[{\"name\":\"Котел\",\"v\":\"увімк\"}]}", w) ==
            WidgetError::None && !strcmp(w.items[0].value, "увімк") && !w.items[0].unit[0]);
  check("without ttl the values stay fresh 300 s", w.ttl == kWidgetTtlDefault);
  check("null is 'not known', not zero",
        parse(oneValue("null"), w) == WidgetError::None && w.items[0].value[0] == 0);
  check("four values are the most",
        parse("{\"title\":\"T\",\"items\":[{\"name\":\"a\",\"v\":1},{\"name\":\"b\",\"v\":2},"
              "{\"name\":\"c\",\"v\":3},{\"name\":\"d\",\"v\":4}]}", w) == WidgetError::None &&
        w.count == 4 && !strcmp(w.items[3].value, "4"));
}

static void testNumbers() {
  char out[17];
  struct { double v; const char* shown; } cases[] = {
      {92, "92"}, {3.5, "3.5"}, {-0.25, "-0.25"}, {21.456, "21.46"}, {0, "0"},
      {-0.001, "0"}, {100.10, "100.1"}, {999999999.99, "999999999.99"}};
  for (const auto& c : cases) {
    const bool ok = formatWidgetNumber(c.v, out, sizeof(out)) && !strcmp(out, c.shown);
    std::string what = std::string("number shown as ") + c.shown;
    check(what.c_str(), ok);
  }
  check("one billion is too long", !formatWidgetNumber(1e9, out, sizeof(out)));
  check("-1e12 is too long", !formatWidgetNumber(-1e12, out, sizeof(out)));
  check("not a number is refused", !formatWidgetNumber(NAN, out, sizeof(out)));
  check("infinity is refused", !formatWidgetNumber(INFINITY, out, sizeof(out)));
}

static void testRefused() {
  struct { const char* what; std::string text; WidgetError error; } cases[] = {
      {"empty text", "", WidgetError::NotJson},
      {"broken JSON", "{\"title\":", WidgetError::NotJson},
      {"a list instead of an object", "[1,2]", WidgetError::NotJson},
      {"too deep", "{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":[[1]]}]}", WidgetError::NotJson},
      {"unknown schema", "{\"schema\":2,\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Schema},
      {"no title", "{\"items\":[{\"name\":\"N\",\"v\":1}]}", WidgetError::Title},
      {"empty title", "{\"title\":\"\",\"items\":[{\"name\":\"N\",\"v\":1}]}", WidgetError::Title},
      {"title of 33 bytes", "{\"title\":\"" + std::string(33, 'x') +
       "\",\"items\":[{\"name\":\"N\",\"v\":1}]}", WidgetError::Title},
      {"line break in the title", "{\"title\":\"a\\nb\",\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Title},
      {"bad UTF-8 in the title", "{\"title\":\"\xc3\",\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Title},
      {"ttl 9", "{\"title\":\"T\",\"ttl\":9,\"items\":[{\"name\":\"N\",\"v\":1}]}", WidgetError::Ttl},
      {"ttl 3601", "{\"title\":\"T\",\"ttl\":3601,\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Ttl},
      {"ttl as text", "{\"title\":\"T\",\"ttl\":\"60\",\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Ttl},
      {"ttl 12.5", "{\"title\":\"T\",\"ttl\":12.5,\"items\":[{\"name\":\"N\",\"v\":1}]}",
       WidgetError::Ttl},
      {"no items", "{\"title\":\"T\"}", WidgetError::Items},
      {"empty items", "{\"title\":\"T\",\"items\":[]}", WidgetError::Items},
      {"five items", "{\"title\":\"T\",\"items\":[{\"name\":\"a\",\"v\":1},{\"name\":\"b\",\"v\":1},"
       "{\"name\":\"c\",\"v\":1},{\"name\":\"d\",\"v\":1},{\"name\":\"e\",\"v\":1}]}",
       WidgetError::Items},
      {"an item that is a number", "{\"title\":\"T\",\"items\":[5]}", WidgetError::Items},
      {"item without a name", "{\"title\":\"T\",\"items\":[{\"v\":1}]}", WidgetError::Name},
      {"name of 25 bytes", "{\"title\":\"T\",\"items\":[{\"name\":\"" + std::string(25, 'n') +
       "\",\"v\":1}]}", WidgetError::Name},
      {"value true", oneValue("true"), WidgetError::Value},
      {"value an object (one level too deep)", oneValue("{\"a\":1}"), WidgetError::NotJson},
      {"value text of 17 bytes", oneValue("\"" + std::string(17, 'v') + "\""), WidgetError::Value},
      {"value empty text", oneValue("\"\""), WidgetError::Value},
      {"value too large", oneValue("1e12"), WidgetError::Value},
      {"unit of 13 bytes", "{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":1,\"u\":\"" +
       std::string(13, 'u') + "\"}]}", WidgetError::Unit},
      {"unit a number", "{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":1,\"u\":5}]}",
       WidgetError::Unit},
      {"text of 513 bytes", oneValue("1") + std::string(513 - oneValue("1").size(), ' '),
       WidgetError::TooLarge},
  };
  for (const auto& c : cases) {
    const std::string what = std::string("refused: ") + c.what;
    check(what.c_str(), parse(c.text) == c.error);
  }
  check("text of 512 bytes is still read",
        parse(oneValue("1") + std::string(512 - oneValue("1").size(), ' ')) == WidgetError::None);
}

static void testStore() {
  WidgetStore store;
  const std::string text = "{\"title\":\"A\",\"ttl\":10,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  check("nothing before the first text", !store.fresh(0) && !store.last() && !store.revision());
  check("a good text is taken", store.put(text.c_str(), text.size(), 1000) == WidgetError::None);
  check("fresh right after", store.fresh(1000) && store.revision() == 1);
  check("fresh until ttl ends", store.fresh(10999) != nullptr);
  check("old after ttl, but kept for the status", !store.fresh(11000) && store.last());
  check("age in seconds", store.ageSec(11000) == 10);
  const std::string bad = "{\"title\":\"B\",\"items\":[]}";
  check("a bad text is refused", store.put(bad.c_str(), bad.size(), 20000) == WidgetError::Items);
  check("a bad text keeps the old values and their age",
        !strcmp(store.last()->title, "A") && store.revision() == 1 && store.ageSec(20000) == 19);
  const std::string next = "{\"title\":\"C\",\"ttl\":60,\"items\":[{\"name\":\"N\",\"v\":2}]}";
  check("a new text replaces the old one",
        store.put(next.c_str(), next.size(), 20000) == WidgetError::None &&
        !strcmp(store.fresh(20000)->title, "C") && store.revision() == 2);
  check("millis() running over keeps the age right",
        store.put(next.c_str(), next.size(), 0xFFFFF000u) == WidgetError::None &&
        store.fresh(0x1000u) != nullptr && store.ageSec(0x1000u) == 8);
  check("a too long text is refused before it is read",
        store.put(next.c_str(), kWidgetMaxBytes + 1, 0) == WidgetError::TooLarge);
}

int main() {
  testGoodText();
  testNumbers();
  testRefused();
  testStore();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
