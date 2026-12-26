// Values from a home server: the reader of the JSON text, the layouts and
// colours of issue 108 (phase 2), and the store with its freshness rules
// (src/MiniWidget.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_widget.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniRotation.h"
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
      {"no value at all (null must be written)", "{\"title\":\"T\",\"items\":[{\"name\":\"N\"}]}",
       WidgetError::Value},
      {"value under another name", "{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"value\":1}]}",
       WidgetError::Value},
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

// A text with one item: `item` holds the fields after "name" and "v":1.
static std::string oneItem(const std::string& item, const std::string& screen = "") {
  return "{\"title\":\"T\"" + screen + ",\"items\":[{\"name\":\"N\",\"v\":1" + item + "}]}";
}

static void testDigits() {
  char out[17];
  struct { double v; int digits; const char* shown; } cases[] = {
      {21.456, 0, "21"}, {21.456, 1, "21.5"}, {21.4, 2, "21.40"}, {92, 1, "92.0"},
      {-0.04, 1, "0.0"}, {-0.4, 0, "0"}, {-1.5, 0, "-2"}, {0.5, 0, "0"}};
  for (const auto& c : cases) {
    const bool ok = formatWidgetNumber(c.v, out, sizeof(out), c.digits) && !strcmp(out, c.shown);
    const std::string what = std::string("rounded with \"d\": ") + c.shown;
    check(what.c_str(), ok);
  }
  WidgetSnapshot w;
  check("\"d\" is used for a number",
        parse("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":3.14159,\"d\":1}]}", w) ==
            WidgetError::None && !strcmp(w.items[0].value, "3.1"));
  check("\"d\" leaves a text value alone",
        parse("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":\"on\",\"d\":0}]}", w) ==
            WidgetError::None && !strcmp(w.items[0].value, "on"));
}

static void testLayouts() {
  WidgetSnapshot w;
  check("no layout: rows", parse(oneItem(""), w) == WidgetError::None &&
        w.layout == WidgetLayout::Rows && !w.status[0] && !w.keep && !w.sec);
  check("\"single\"", parse(oneItem("", ",\"layout\":\"single\""), w) == WidgetError::None &&
        w.layout == WidgetLayout::Single);
  check("\"status\" with its text",
        parse(oneItem("", ",\"layout\":\"status\",\"status\":\"Мережа\""), w) ==
            WidgetError::None && w.layout == WidgetLayout::Status &&
        !strcmp(w.status, "Мережа"));
  check("an unknown layout is shown as rows",
        parse(oneItem("", ",\"layout\":\"gauge\""), w) == WidgetError::None &&
        w.layout == WidgetLayout::Rows);
  check("a layout that is not a text is shown as rows",
        parse(oneItem("", ",\"layout\":3"), w) == WidgetError::None &&
        w.layout == WidgetLayout::Rows);
  check("\"keep\" and \"sec\"", parse(oneItem("", ",\"keep\":600,\"sec\":20"), w) ==
        WidgetError::None && w.keep == 600 && w.sec == 20);
}

/** The charge drawn for the value `v` with the unit `unit`. */
static int chargeOf(const char* v, const char* unit) {
  WidgetSnapshot w;
  const std::string text = std::string("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":") +
                           v + ",\"u\":\"" + unit + "\"}]}";
  return parse(text, w) == WidgetError::None ? batteryCharge(w.items[0]) : -99;
}

static void testBattery() {
  const struct { const char* v; const char* unit; int charge; } cases[] = {
      {"92", "%", 92},      {"92", "", 92},         {"0", "%", 0},
      {"100", "%", 100},    {"99.96", "%", 99},     {"0.4", "%", 0},
      {"\"85\"", "%", 85},  {"null", "%", kChargeUnknown},
      {"100.5", "%", kNotACharge}, {"101", "%", kNotACharge},
      {"-1", "%", kNotACharge},    {"4000000", "%", kNotACharge},
      {"\"full\"", "%", kNotACharge}, {"\"9 of 10\"", "%", kNotACharge},
      {"92", "V", kNotACharge},    {"null", "V", kNotACharge}};
  for (const auto& c : cases)
    check((std::string("charge of ") + c.v + " " + c.unit).c_str(),
          chargeOf(c.v, c.unit) == c.charge);

  WidgetSnapshot w;
  const std::string battery = ",\"layout\":\"battery\",\"status\":\"On battery\"";
  check("\"battery\" with a charge", parse(oneItem("", battery), w) == WidgetError::None &&
        w.layout == WidgetLayout::Battery && !strcmp(w.status, "On battery"));
  check("\"battery\" without a charge is shown as rows",
        parse("{\"title\":\"T\",\"layout\":\"battery\",\"items\":["
              "{\"name\":\"Input\",\"v\":230,\"u\":\"V\"}]}", w) == WidgetError::None &&
        w.layout == WidgetLayout::Rows);
  // What Home Assistant sends while the station does not answer
  // (docs/LOCAL_API.md, tests/test_battery_example.py).
  check("\"battery\" of a station without an answer",
        parse("{\"title\":\"EcoFlow\",\"ttl\":180,\"keep\":600,\"layout\":\"battery\","
              "\"status\":\"State unknown\",\"items\":["
              "{\"name\":\"Charge\",\"v\":null,\"u\":\"%\",\"lo\":30},{\"name\":\"Input\",\"v\":null,\"u\":\"W\"},"
              "{\"name\":\"Output\",\"v\":null,\"u\":\"W\"},{\"name\":\"Time left\",\"v\":null,\"u\":\"min\"}]}",
              w) == WidgetError::None &&
            w.layout == WidgetLayout::Battery && !strcmp(w.status, "State unknown") &&
            batteryCharge(w.items[0]) == kChargeUnknown);
}

static void testCards() {
  WidgetSnapshot w;
  const std::string two = "{\"title\":\"T\",\"layout\":\"cards\",\"items\":["
                          "{\"name\":\"CPU\",\"v\":42,\"u\":\"%\"},"
                          "{\"name\":\"VMs\",\"v\":9}]}";
  check("\"cards\"", parse(two, w) == WidgetError::None && w.layout == WidgetLayout::Cards);
  check("\"cards\" with one value is \"single\"",
        parse(oneItem("", ",\"layout\":\"cards\""), w) == WidgetError::None &&
        w.layout == WidgetLayout::Single);
  // An inverter without an answer (docs/LOCAL_API.md): "st" may be null too.
  check("\"st\":null is no colour",
        parse("{\"title\":\"T\",\"layout\":\"cards\",\"items\":[{\"name\":\"Sun\",\"v\":null,"
              "\"u\":\"W\"},{\"name\":\"Grid\",\"v\":null,\"st\":null}]}", w) == WidgetError::None &&
        w.items[1].tone == WidgetTone::Plain && !w.items[1].value[0]);
  const struct { const char* v; const char* unit; bool bar; } cases[] = {
      {"42", "%", true}, {"0", "%", true},   {"null", "%", true}, {"101", "%", false},
      {"9", "", false},  {"53", "C", false}, {"\"on\"", "%", false}};
  for (const auto& c : cases) {
    const std::string text = std::string("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":") +
                             c.v + ",\"u\":\"" + c.unit + "\"}]}";
    check((std::string("bar of ") + c.v + " " + c.unit).c_str(),
          parse(text, w) == WidgetError::None && widgetHasBar(w.items[0]) == c.bar);
  }
}

static void testTones() {
  struct { const char* what; std::string item; WidgetTone tone; } cases[] = {
      {"no colour fields", "", WidgetTone::Plain},
      {"\"st\":\"ok\"", ",\"st\":\"ok\"", WidgetTone::Ok},
      {"\"st\":\"warn\"", ",\"st\":\"warn\"", WidgetTone::Warn},
      {"\"st\":\"bad\"", ",\"st\":\"bad\"", WidgetTone::Bad},
      {"inside lo..hi", ",\"lo\":0,\"hi\":2", WidgetTone::Plain},
      {"on the edge lo", ",\"lo\":1", WidgetTone::Plain},
      {"below lo", ",\"lo\":1.5", WidgetTone::Warn},
      {"above hi", ",\"hi\":0.5", WidgetTone::Warn},
      {"\"st\" wins over hi", ",\"hi\":0.5,\"st\":\"bad\"", WidgetTone::Bad},
  };
  for (const auto& c : cases) {
    WidgetSnapshot w;
    const std::string what = std::string("colour: ") + c.what;
    check(what.c_str(), parse(oneItem(c.item), w) == WidgetError::None &&
          w.items[0].tone == c.tone);
  }
  WidgetSnapshot w;
  check("limits leave a not known value alone",
        parse("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":null,\"lo\":5}]}", w) ==
            WidgetError::None && w.items[0].tone == WidgetTone::Plain);
  check("limits leave a text value alone",
        parse("{\"title\":\"T\",\"items\":[{\"name\":\"N\",\"v\":\"on\",\"hi\":0}]}", w) ==
            WidgetError::None && w.items[0].tone == WidgetTone::Plain);
}

static void testRefusedTemplates() {
  struct { const char* what; std::string text; WidgetError error; } cases[] = {
      {"keep -1", oneItem("", ",\"keep\":-1"), WidgetError::Keep},
      {"keep 3601", oneItem("", ",\"keep\":3601"), WidgetError::Keep},
      {"keep as text", oneItem("", ",\"keep\":\"60\""), WidgetError::Keep},
      {"sec 4", oneItem("", ",\"sec\":4"), WidgetError::Sec},
      {"sec 301", oneItem("", ",\"sec\":301"), WidgetError::Sec},
      {"status of 33 bytes", oneItem("", ",\"status\":\"" + std::string(33, 's') + "\""),
       WidgetError::Status},
      {"status a number", oneItem("", ",\"status\":5"), WidgetError::Status},
      {"d 3", oneItem(",\"d\":3"), WidgetError::Digits},
      {"d -1", oneItem(",\"d\":-1"), WidgetError::Digits},
      {"d 1.5", oneItem(",\"d\":1.5"), WidgetError::Digits},
      {"lo as text", oneItem(",\"lo\":\"5\""), WidgetError::Limits},
      {"hi true", oneItem(",\"hi\":true"), WidgetError::Limits},
      {"lo above hi", oneItem(",\"lo\":5,\"hi\":4"), WidgetError::Limits},
      {"unknown st", oneItem(",\"st\":\"red\""), WidgetError::Tone},
      {"st a number", oneItem(",\"st\":1"), WidgetError::Tone},
  };
  for (const auto& c : cases) {
    const std::string what = std::string("refused: ") + c.what;
    check(what.c_str(), parse(c.text) == c.error);
  }
}

// "keep": old values stay on the screen, grey, and then go.
static void testKeepOldValues() {
  WidgetStore store;
  const std::string text = oneItem("", ",\"ttl\":10,\"keep\":120");
  check("taken with keep", store.put(text.c_str(), text.size(), 1000) == WidgetError::None);
  const uint32_t fresh = store.drawKey(5000);
  check("fresh before ttl", store.fresh(10999) && !store.stale(10999));
  check("old after ttl, but still shown",
        !store.fresh(11000) && store.stale(11000) && store.shown(11000));
  check("the screen is drawn again when the values get old", store.drawKey(11000) != fresh);
  check("and again every minute", store.drawKey(11000) == store.drawKey(60999) &&
        store.drawKey(61000) != store.drawKey(60999));
  check("still shown just before ttl + keep", store.shown(130999) != nullptr);
  check("dropped after ttl + keep", !store.shown(131000) && !store.stale(131000));
  check("and not back again", !store.shown(1000));
  check("new values are fresh again",
        store.put(text.c_str(), text.size(), 200000) == WidgetError::None &&
        store.fresh(200000) && !store.stale(200000));
}

// "keep" across the wrap of millis(): ttl + keep is at most two hours.
static void testKeepMillisWrap() {
  WidgetStore store;
  const std::string text = oneItem("", ",\"ttl\":3600,\"keep\":3600");
  store.put(text.c_str(), text.size(), 0xFFFFF000u);
  check("old across the wrap", store.stale(0xFFFFF000u + 3600000u) &&
        store.shown(0xFFFFF000u + 7199999u));
  check("dropped across the wrap", !store.shown(0xFFFFF000u + 7200000u));
}

// "sec": the home server screen stays as long as its values ask.
static void testOwnScreenTime() {
  Rotation r;
  const uint16_t mask = kTimePageMask | kWidgetsPageMask;
  const ScreenOrder order = kDefaultScreenOrder;
  r.update(0, mask, 10, false, ScreenAction::None, order, 30);
  check("the other screens keep the usual time",
        r.update(10000, mask, 10, false, ScreenAction::None, order, 30) == Page::Widgets);
  check("the home server screen stays its own 30 s",
        r.update(39999, mask, 10, false, ScreenAction::None, order, 30) == Page::Widgets);
  check("and then the next screen comes",
        r.update(40000, mask, 10, false, ScreenAction::None, order, 30) == Page::Time);
  check("a shorter own time works as well",
        r.update(50000, mask, 10, false, ScreenAction::None, order, 5) == Page::Widgets &&
        r.update(55000, mask, 10, false, ScreenAction::None, order, 5) == Page::Time);
}

static void testStore() {
  WidgetStore store;
  const std::string text = "{\"title\":\"A\",\"ttl\":10,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  check("nothing before the first text", !store.fresh(0) && !store.revision());
  check("a good text is taken", store.put(text.c_str(), text.size(), 1000) == WidgetError::None);
  check("fresh right after", store.fresh(1000) && store.revision() == 1);
  check("fresh until ttl ends", store.fresh(10999) != nullptr && store.ageSec(10999) == 9);
  const std::string bad = "{\"title\":\"B\",\"items\":[]}";
  check("a bad text is refused", store.put(bad.c_str(), bad.size(), 5000) == WidgetError::Items);
  check("a bad text keeps the old values and their age",
        !strcmp(store.fresh(5000)->title, "A") && store.revision() == 1 && store.ageSec(5000) == 4);
  check("old after ttl", !store.fresh(11000));
  check("old values are dropped, not kept", !store.fresh(1000));
  const std::string next = "{\"title\":\"C\",\"ttl\":60,\"items\":[{\"name\":\"N\",\"v\":2}]}";
  check("a new text replaces the old one",
        store.put(next.c_str(), next.size(), 20000) == WidgetError::None &&
        !strcmp(store.fresh(20000)->title, "C") && store.revision() == 2);
  check("a too long text is refused before it is read",
        store.put(next.c_str(), kWidgetMaxBytes + 1, 0) == WidgetError::TooLarge);
}

// Alerts come first: the store gives its memory back when an alert check
// was short of memory, and takes no new values for kWidgetYieldMs.
static void testYieldToAlerts() {
  WidgetStore store;
  const std::string text = "{\"title\":\"A\",\"ttl\":3600,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  store.put(text.c_str(), text.size(), 1000);
  store.yieldToAlerts(2000);
  check("the values are dropped at once", !store.fresh(2000));
  check("new values are refused during the pause",
        store.put(text.c_str(), text.size(), 2000 + kWidgetYieldMs - 1) == WidgetError::Paused &&
        !store.fresh(2000 + kWidgetYieldMs - 1));
  store.yieldToAlerts(60000);
  check("another short alert check starts the pause again",
        store.put(text.c_str(), text.size(), 2000 + kWidgetYieldMs) == WidgetError::Paused);
  check("values are taken again after the pause",
        store.put(text.c_str(), text.size(), 60000 + kWidgetYieldMs) == WidgetError::None &&
        store.fresh(60000 + kWidgetYieldMs) != nullptr);
  WidgetStore wrap;
  wrap.yieldToAlerts(0xFFFFF000u);
  check("the pause ends across the wrap of millis()",
        wrap.paused(0x1000u) && !wrap.paused(0xFFFFF000u + kWidgetYieldMs));
}

// Switching the screen off frees the values; an alert pause goes on.
static void testClearOnScreenOff() {
  WidgetStore store;
  const std::string text = "{\"title\":\"A\",\"ttl\":3600,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  store.put(text.c_str(), text.size(), 1000);
  store.clear();
  check("a switched off screen keeps no values", !store.fresh(1001));
  check("nothing comes back when the screen is on again", !store.fresh(2000));
  check("the next text is taken as usual",
        store.put(text.c_str(), text.size(), 3000) == WidgetError::None && store.fresh(3000));
  store.yieldToAlerts(4000);
  store.clear();
  check("switching off does not end the alert pause",
        store.put(text.c_str(), text.size(), 5000) == WidgetError::Paused);
}

// A memory for reading the text that has no room at all.
class NoRoom : public ArduinoJson::Allocator {
 public:
  void* allocate(size_t) override { return nullptr; }
  void deallocate(void*) override {}
  void* reallocate(void*, size_t) override { return nullptr; }
};

// No memory to read a good text is the panel's trouble, not a bad text.
static void testNoMemoryToRead() {
  NoRoom noRoom;
  WidgetStore store;
  const std::string text = "{\"title\":\"A\",\"ttl\":60,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  store.put(text.c_str(), text.size(), 1000);
  const std::string next = "{\"title\":\"B\",\"ttl\":60,\"items\":[{\"name\":\"N\",\"v\":2}]}";
  JsonDocument full(&noRoom);
  check("no memory to read a good text is NoMemory, not NotJson",
        store.put(full, next.c_str(), next.size(), 5000) == WidgetError::NoMemory);
  check("the old values and their age stay",
        !strcmp(store.fresh(5000)->title, "A") && store.revision() == 1 && store.ageSec(5000) == 4);
  check("a broken text is still NotJson", parse("{\"title\":") == WidgetError::NotJson);
}

// millis() starts again from 0 after about 49.7 days.
static void testMillisWrap() {
  WidgetStore store;
  const std::string text = "{\"title\":\"W\",\"ttl\":60,\"items\":[{\"name\":\"N\",\"v\":1}]}";
  store.put(text.c_str(), text.size(), 0xFFFFF000u);
  check("fresh across the wrap of millis()", store.fresh(0x1000u) && store.ageSec(0x1000u) == 8);
  check("old 60 s after, across the wrap", !store.fresh(0xFFFFF000u + 60000u));
  // One or more full wraps later, millis() reads 1 s after the values came
  // again. Without the drop they would look fresh once more.
  check("old values stay old after full wraps of millis()", !store.fresh(0xFFFFF000u + 1000u));
  WidgetStore kept;
  kept.put(text.c_str(), text.size(), 1000);
  check("values never asked about while old are still dropped when asked late",
        kept.fresh(1000 + 120000u) == nullptr && kept.fresh(1000) == nullptr);
}

// The home server screen is an ordinary rotation screen: an alert that
// must take over the screen wins over it, and it leaves the rotation when
// its values are old (activeScreens() then clears its bit).
static void testAlertPriority() {
  Rotation r;
  const uint16_t mask = kTimePageMask | kWidgetsPageMask;
  const ScreenOrder order = kDefaultScreenOrder;
  check("the screen is in the rotation", r.update(0, mask, 5, false) == Page::Time &&
        r.update(5000, mask, 5, false, ScreenAction::None, order) == Page::Widgets);
  check("an alert takes the screen over",
        r.update(6000, mask, 5, interruptRotation(Alert::Active, true)) == Page::Alert);
  check("the rotation alert slot goes with it",
        rotationScreens(mask, Alert::Active, false, true) == (mask | kAlertPageMask));
  check("old values: the screen leaves the rotation at once",
        r.update(7000, kTimePageMask, 5, false) == Page::Time);
}

int main() {
  testGoodText();
  testNumbers();
  testRefused();
  testStore();
  testYieldToAlerts();
  testClearOnScreenOff();
  testNoMemoryToRead();
  testMillisWrap();
  testAlertPriority();
  testDigits();
  testLayouts();
  testBattery();
  testCards();
  testTones();
  testRefusedTemplates();
  testKeepOldValues();
  testKeepMillisWrap();
  testOwnScreenTime();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
