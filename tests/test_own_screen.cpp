// Test of the screens the owner builds (src/MiniOwnScreen.h): their saved
// text, the days to a date, the JSON form and their places in the rotation
// (Rotation of src/MiniRotation.h).
//
//   g++ -std=c++17 -Wall -Wextra -I src -I <ArduinoJson folder>
//     -I tests/host_settings tests/test_own_screen.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

#include "MiniOwnScreen.h"

using namespace uspmini;

namespace {

int failed = 0;

void check(const char* name, bool ok) {
  if (!ok) std::printf("FAIL %s\n", name);
  failed += !ok;
}

void layouts() {
  const char* at = "Home|c31|w20Outside|n1420270101New Year";
  OwnRow row;
  check("name", ownTitleLength(at) == 4);
  check("clock", nextOwnRow(at, row) && row.kind == 'c' && row.size == 3 && row.color == 1 &&
        !row.text[0]);
  check("text before a value", nextOwnRow(at, row) && row.kind == 'w' &&
        !std::strcmp(row.text, "Outside"));
  check("date", nextOwnRow(at, row) && row.year == 2027 && row.month == 1 && row.day == 1 &&
        !std::strcmp(row.text, "New Year"));
  check("no more rows", !nextOwnRow(at, row) && !*at);
  for (const char* good : {"", "|c30", "Home|t10x", "|110|220|330", "|c30|c30Now|t20a",
                           "|t10a|t10b|t10c|t10d|t10e|t10f", "|n1020280229Leap day", "|r20", "Panel|r23Net|A20|W10Weather|S30"})
    check(good, validOwnLayout(good));
  for (const char* bad : {"Home", "Home|", "|c3", "|x10", "|c00", "|c40", "|c36", "|c3a", "|t10", "|a10", "|w1", "|R10", "|r00", "|A16", "|S4",
                          "|510", "|c10|", "||c10", "|n10", "|n102027010", "|n1020270230",
                          "|n1020271301", "|n1020230101", "|n1021000101", "|n10|c10",
                          "|t10a|t10b|t10c|t10d|t10e|t10f|t10g", "|c30|c30|c30", "|t30a|t30b|t30c|t20d"})
    check(bad, !validOwnLayout(bad));
  const std::string longest = "|t10" + std::string(48, 'a');
  check("longest row", validOwnLayout(longest.c_str()));
  check("longer row", !validOwnLayout((longest + "a").c_str()));
  check("long name", !validOwnLayout((std::string(49, 'a') + "|c10").c_str()));
  const char* ages = "|r20|A10|W31Sky";
  check("Wi-Fi row", nextOwnRow(ages, row) && row.kind == 'r' && !ownAgeKind(row.kind));
  check("age rows", nextOwnRow(ages, row) && row.kind == 'A' && ownAgeKind(row.kind) &&
        nextOwnRow(ages, row) && row.kind == 'W' && !std::strcmp(row.text, "Sky"));
  check("the age of the weather asks for no weather", !ownHasKind("|W10", 'w', 'w'));
  check("nor for a home server", !ownHasKind("|r10|A10|W10|S10", '1', '4'));
  check("kinds", ownHasKind("|c10|320", '1', '4') && !ownHasKind("|c10|t203", '1', '4'));
}

/** Days from the date `now` (as in tm) to the date in `text`. */
long left(int year, int month, int day, const char* text) {
  OwnRow row{};
  tm now{};
  now.tm_year = year - 1900;
  now.tm_mon = month - 1;
  now.tm_mday = day;
  return readOwnDate(text, row) ? ownDaysLeft(row, now) : 999999;
}

void days() {
  check("today", left(2026, 12, 24, "20261224") == 0);
  check("over the new year", left(2026, 12, 24, "20270101") == 8);
  check("a day ago", left(2027, 1, 1, "20261231") == -1);
  check("leap year", left(2028, 2, 28, "20280301") == 2 && left(2027, 2, 28, "20270301") == 1);
  check("a year", left(2027, 3, 1, "20280301") == 366 && left(2026, 3, 1, "20270301") == 365);
}

bool accepted(const char* json) {
  JsonDocument doc;
  return !deserializeJson(doc, json) && validOwnScreens(doc.as<JsonVariantConst>());
}

void json() {
  check("two screens", accepted(R"([{"on":true,"at":0,"layout":"A|c30"},{"on":false,"at":17,"layout":""}])"));
  for (const char* bad : {
           "null", "[]", "{}", R"([{"on":true,"at":0,"layout":"A|c30"}])",
           R"([{"on":true,"at":3,"layout":""},{"on":true,"at":3,"layout":""}])",
           R"([{"on":true,"at":3,"layout":""},{"on":true,"at":18,"layout":""}])",
           R"([{"on":true,"at":-1,"layout":""},{"on":true,"at":3,"layout":""}])",
           R"([{"on":1,"at":2,"layout":""},{"on":true,"at":3,"layout":""}])",
           R"([{"on":true,"at":2},{"on":true,"at":3,"layout":""}])",
           R"([{"on":true,"at":2,"layout":"A|z10"},{"on":true,"at":3,"layout":""}])",
           R"([{"on":true,"at":2,"layout":"A|t10a\nb"},{"on":true,"at":3,"layout":""}])"})
    check(bad, !accepted(bad));
  const std::string row = "|t10" + std::string(38, 'a');   // 42 bytes
  const auto with = [&row](const char* end) {
    return R"([{"on":true,"at":2,"layout":")" + row + row + row + end +
           R"("},{"on":true,"at":3,"layout":""}])";
  };
  check("128 bytes", accepted(with("aa").c_str()));
  check("129 bytes", !accepted(with("aaa").c_str()));

  JsonDocument doc;
  OwnScreen screens[kOwnScreens], copy[kOwnScreens];
  ScreenOrder order = kDefaultScreenOrder, places = kDefaultScreenOrder;
  placeOwnScreens(order, 4, 9);
  ScreenMask on = kTimePageMask | kOwn2PageMask, read = kWeatherPageMask | kOwn1PageMask;
  screens[1].layout = "Дім|c30";
  writeOwnScreens(doc.to<JsonArray>(), screens, order, on);
  check("what is written is accepted", validOwnScreens(doc.as<JsonVariantConst>()));
  readOwnScreens(doc.as<JsonVariantConst>(), copy, places, read);
  check("and read back", read == (kWeatherPageMask | kOwn2PageMask) && copy[1].layout == "Дім|c30" &&
        places == order &&
        ownPlace(places, Page::Own1) == 4 && ownPlace(places, Page::Own2) == 9);
  // The settings are always in memory, a screen nobody built must cost little.
  check("the text is not kept inside", sizeof(OwnScreen) < kOwnBytes);
}

/** The rotation with a turn of 10 seconds; `turn` 0, 1, 2 and so on. */
struct Panel {
  Rotation rotation;
  ScreenOrder order = kDefaultScreenOrder;
  ScreenPlan plan;
  ScreenMask mask = kTimePageMask | kPowerPageMask;
  Page at(uint32_t turn, bool alarm = false) {
    return rotation.update(turn * 10000u, mask, 10, alarm, ScreenAction::None, order, 0, &plan);
  }
  /** True when the turns from 0 on show `pages`. */
  bool shows(std::initializer_list<Page> pages) {
    uint32_t turn = 0;
    for (Page page : pages)
      if (at(turn++) != page) return false;
    return true;
  }
};

void rotation() {
  Panel p;
  check("off: as before", p.shows({Page::Time, Page::Power, Page::Time}));
  p = {};
  p.mask |= kOwnPageMask;
  check("at the end", p.shows({Page::Time, Page::Power, Page::Own1, Page::Own2, Page::Time}));
  p = {};
  placeOwnScreens(p.order, 0, 2);
  p.mask |= kOwnPageMask;   // Own1, Time, Own2 and the others
  check("in front and between", p.shows({Page::Own1, Page::Time, Page::Own2, Page::Power, Page::Own1}));
  p = {};
  placeOwnScreens(p.order, 5, 4);
  p.mask |= kOwn1PageMask;
  check("only one is on", p.shows({Page::Time, Page::Own1, Page::Power, Page::Time}));
  p = {};
  p.mask |= kOwn2PageMask;
  p.plan.pinned = uint8_t(Page::Own2);
  check("pinned", p.shows({Page::Own2, Page::Own2, Page::Own2}));
  check("an alert comes first", p.at(3, true) == Page::Alert && p.at(4) == Page::Own2);
  p.mask |= kAlertPageMask;   // the alert as a screen of the rotation
  bool alert = false;
  for (uint32_t turn = 5; turn < 10; ++turn) alert = alert || p.at(turn) == Page::Alert;
  check("nothing is pinned while the alert has its turns", alert);
  p = {};
  p.mask |= kOwn1PageMask;
  p.plan.seconds[uint8_t(Page::Own1)] = 20;
  check("own time", p.shows({Page::Time, Page::Power, Page::Own1, Page::Own1, Page::Time}));
  check("asked for", p.rotation.show(50000, p.mask, Page::Own1) && p.at(5) == Page::Own1);
  check("not while it is off", !p.rotation.show(50000, p.mask, Page::Own2));
}

/** Every pair of places keeps all the other screens, each once. */
void places() {
  for (uint8_t a = 0; a < kScreenIds; ++a)
    for (uint8_t b = 0; b < kScreenIds; ++b) {
      if (a == b) continue;
      Panel p;
      p.mask = kPageMask;
      placeOwnScreens(p.order, a, b);
      check("at its place", p.order.ids[a] == 16 && p.order.ids[b] == 17);
      const unsigned screens = screenCount(kPageMask);
      uint32_t seen = 0;
      for (unsigned turn = 0; turn < screens; ++turn) {
        const Page page = p.at(turn);
        seen |= 1u << uint8_t(page);
      }
      unsigned count = 0;
      for (; seen; seen &= seen - 1) ++count;
      check("each screen once", count == screenCount(visibleScreens(kPageMask)));
    }
}

}  // namespace

int main() {
  layouts();
  days();
  json();
  rotation();
  places();
  Page page;
  check("names", pageByName("own2", page) && page == Page::Own2);
  std::printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
