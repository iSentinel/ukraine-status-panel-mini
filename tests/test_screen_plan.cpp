// Tries the owner's wishes for the rotation on a computer: own time of a
// screen, a pinned screen (src/MiniRotation.h), screens shown on an event
// (src/MiniScreenEvents.h) and their JSON form (src/MiniScreenPlan.h).
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I <ArduinoJson folder>
//     tests/test_screen_plan.cpp -o /tmp/t && /tmp/t
//
// Above all: neither a pinned screen nor an event ever hides an alert.
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniScreenPlan.h"

using namespace uspmini;

namespace {

int failed = 0;

/** Prints one check and counts it when it failed. */
void check(const char* name, bool ok) {
  std::printf("%-62s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) ++failed;
}

constexpr uint16_t kScreens = kTimePageMask | kWeatherPageMask | kPowerPageMask;

/** A panel with a common time of 15 seconds: what readPage() does. */
struct Panel {
  Rotation rotation;
  ScreenPlan plan;
  bool priority = true;     // "miniAlertPriority"
  bool inRotation = false;  // "miniAlertInRotation"
  Alert alert = Alert::Clear;
  uint16_t screens = kScreens;

  uint16_t mask() const { return rotationScreens(screens, alert, priority, inRotation); }
  Page at(uint32_t second, ScreenAction action = ScreenAction::None, uint16_t widgetsSec = 0) {
    return rotation.update(second * 1000u, mask(), 15, interruptRotation(alert, priority),
                           action, kDefaultScreenOrder, widgetsSec, &plan);
  }
};

void ownTimes() {
  Panel p;
  p.plan.seconds[uint8_t(Page::Weather)] = 40;
  p.plan.seconds[uint8_t(Page::Time)] = 5;
  check("own time: the clock 5 s", p.at(0) == Page::Time && p.at(4) == Page::Time &&
                                       p.at(5) == Page::Weather);
  check("own time: the weather 40 s", p.at(44) == Page::Weather && p.at(45) == Page::Power);
  check("no own time: the common 15 s", p.at(59) == Page::Power && p.at(60) == Page::Time);
  Panel w;
  w.screens = kWidgetsPageMask | kTimePageMask;
  w.plan.seconds[uint8_t(Page::Widgets)] = 100;
  w.at(0);
  w.at(15);
  check("home server values bring their own time: it wins",
        w.at(34, ScreenAction::None, 20) == Page::Widgets &&
            w.at(35, ScreenAction::None, 20) == Page::Time);
}

// One turn of a screen, asked by a screen that changes its own views (sport).
void oneTurn() {
  ScreenPlan plan;
  plan.seconds[uint8_t(Page::Sports)] = 40;
  check("the turn: own time first", screenTurn(&plan, Page::Sports, 15) == 40);
  check("the turn: else the common one", screenTurn(&plan, Page::Time, 15) == 15 &&
                                             screenTurn(nullptr, Page::Sports, 15) == 15);
}

void pinnedScreen() {
  Panel p;
  p.plan.pinned = uint8_t(Page::Weather);
  check("pinned: shown at the start", p.at(0) == Page::Weather);
  bool stays = true;
  for (uint32_t s = 1; s < 600; ++s) stays &= p.at(s) == Page::Weather;
  check("pinned: stays", stays);
  check("a touch shows the next screen", p.at(600, ScreenAction::Next) == Page::Power);
  check("... for one turn", p.at(614) == Page::Power && p.at(615) == Page::Weather);
  check("a screen asked for has one turn too",
        p.rotation.show(620000, p.mask(), Page::Time) && p.at(634) == Page::Time &&
            p.at(635) == Page::Weather);
  p.at(640, ScreenAction::Next);
  check("a long touch goes back at once", p.at(641, ScreenAction::First) == Page::Weather);
  p.plan.pinned = uint8_t(Page::Power);
  check("another pin works at once", p.at(642) == Page::Power);
  p.plan.pinned = kNoPin;
  check("no pin: rotation from the first screen", p.at(643) == Page::Time && p.at(658) == Page::Weather);
}

void pinnedButGone() {
  Panel p;
  p.plan.pinned = uint8_t(Page::Widgets);   // switched off, or no fresh values
  check("pinned screen not shown now: usual rotation",
        p.at(0) == Page::Time && p.at(15) == Page::Weather);
  p.screens |= kWidgetsPageMask;
  check("it is back: pinned again", p.at(16) == Page::Widgets && p.at(400) == Page::Widgets);
  p.plan.pinned = 200;   // never saved, but must do no harm
  check("a wrong number pins nothing", p.at(401) == Page::Time && p.at(416) != Page::Time);
}

void alertsFirst() {
  Panel p;
  p.plan.pinned = uint8_t(Page::Weather);
  p.at(0);
  p.alert = Alert::Active;
  check("priority alert over a pinned screen", p.at(1) == Page::Alert && p.at(500) == Page::Alert);
  p.alert = Alert::StaleActive;
  check("... also when its data is old", p.at(501) == Page::Alert);
  p.alert = Alert::Clear;
  check("the pinned screen is back after it", p.at(502) == Page::Weather);

  Panel r;
  r.priority = false;
  r.inRotation = true;
  r.plan.pinned = uint8_t(Page::Weather);
  r.at(0);
  r.alert = Alert::Active;
  bool seen = false;
  for (uint32_t s = 1; s <= 60; ++s) seen |= r.at(s) == Page::Alert;
  check("alert in the rotation: nothing is pinned, it has its turn", seen);
  r.alert = Alert::Clear;
  r.at(61);
  check("... and after it the screen is pinned again",
        r.at(80) == Page::Weather && r.at(200) == Page::Weather);
}

void outageEvent() {
  ScreenEvents e;
  check("no outage known", !e.outageNear(-1, 0));
  check("31 minutes: not yet", !e.outageNear(31, 1000));
  check("30 minutes: once", e.outageNear(30, 1000) && !e.outageNear(30, 1000) &&
                                !e.outageNear(11, 1000));
  check("10 minutes: once more", e.outageNear(10, 1000) && !e.outageNear(9, 1000) &&
                                     !e.outageNear(0, 1000));
  check("the next outage counts anew", e.outageNear(30, 1500));
  ScreenEvents late;
  check("panel started 7 minutes before: one time only",
        late.outageNear(7, 1000) && !late.outageNear(6, 1000));
}

void mainsEvent() {
  ScreenEvents e;
  check("the first state is no change", !e.mainsChanged(Mains::Unknown) && !e.mainsChanged(Mains::On));
  check("off", e.mainsChanged(Mains::Off) && !e.mainsChanged(Mains::Off));
  check("unknown in between is no change", !e.mainsChanged(Mains::Unknown) && !e.mainsChanged(Mains::Off));
  check("on again", e.mainsChanged(Mains::On));
  Page page = Page::Time;
  check("mains screen: SvitloBot first",
        mainsPage(kSvitlobotPageMask | kVoltagePageMask | kPowerPageMask, page) && page == Page::Svitlobot);
  check("then the voltage", mainsPage(kVoltagePageMask | kPowerPageMask, page) && page == Page::Voltage);
  check("then the schedule", mainsPage(kPowerPageMask, page) && page == Page::Power);
  check("none of them is on: no event", !mainsPage(kTimePageMask, page));
}

void eventQueue() {
  ScreenEvents e;
  Page page = Page::Time;
  check("nothing asked", !e.due(0, false, kAllEvents, page));
  e.ask(1000, Page::Power, kEventMains);
  check("waits while an alert is on", !e.due(1000, true, kAllEvents, page) && !e.due(200000, true, kAllEvents, page));
  check("shown after it, once", e.due(200001, false, kAllEvents, page) && page == Page::Power &&
                                    !e.due(200002, false, kAllEvents, page));
  e.ask(200003, Page::Voltage, kEventMains);
  e.ask(200004, Page::Svitlobot, kEventMains);
  check("pause of a minute between two events", !e.due(260000, false, kAllEvents, page));
  check("the newest one is kept", e.due(260001, false, kAllEvents, page) && page == Page::Svitlobot);
  e.ask(400000, Page::Power, kEventMains);
  check("too old after five minutes", !e.due(700000, true, kAllEvents, page) && !e.due(700001, false, kAllEvents, page));
  e.ask(750000, Page::Power, kEventOutage);
  check("switched off while it waits", !e.due(750001, true, kEventMains, page) &&
                                           !e.due(750002, false, kAllEvents, page));
  e.rest(800000);
  e.ask(800001, Page::Power, kEventMains);
  check("the owner's own choice stays a minute first",
        !e.due(859999, false, kAllEvents, page) && e.due(860000, false, kAllEvents, page));
  // millis() starts again from 0 after 49.7 days.
  ScreenEvents w;
  w.rest(UINT32_MAX - 10);
  w.ask(UINT32_MAX - 5, Page::Power, kEventMains);
  check("millis() overflow", !w.due(100, false, kAllEvents, page) && w.due(60000, false, kAllEvents, page));
  // An event every second for an hour takes at most one turn a minute.
  ScreenEvents flood;
  int shown = 0;
  for (uint32_t s = 0; s < 3600; ++s) {
    flood.ask(s * 1000, Page::Power, kEventMains);
    shown += flood.due(s * 1000, false, kAllEvents, page);
  }
  check("a flood of events: once a minute", shown == 60);
}

/** readScreenPlan() for a JSON text. */
bool read(const char* json, ScreenPlan& plan) {
  JsonDocument doc;
  return !deserializeJson(doc, json) && readScreenPlan(doc.as<JsonVariantConst>(), plan);
}

/** writeScreenPlan() as text. */
std::string written(const ScreenPlan& plan) {
  JsonDocument doc;
  writeScreenPlan(doc.to<JsonObject>(), plan);
  std::string text;
  serializeJson(doc, text);
  return text;
}

void json() {
  ScreenPlan plan;
  check("nothing set: short text", written(plan) == R"({"sec":[],"pin":-1,"events":0})");
  check("read", read(R"({"sec":[0,30,0,300],"pin":3,"events":3})", plan) &&
                    plan.seconds[1] == 30 && plan.seconds[3] == 300 && plan.pinned == 3 &&
                    plan.events == kAllEvents);
  check("written as read", written(plan) == R"({"sec":[0,30,0,300],"pin":3,"events":3})");
  check("a key left out keeps its value", read(R"({"events":1})", plan) && plan.pinned == 3 &&
                                              plan.seconds[1] == 30 && plan.events == 1);
  const std::string before = written(plan);
  bool refused = true;
  for (const char* wrong : {"[]", "null", "5", R"({"sec":[4]})", R"({"sec":[301]})", R"({"sec":[-5]})",
                            R"({"sec":["9"]})", R"({"sec":[9.5]})", R"({"sec":9})", R"({"sec":null})",
                            R"({"sec":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]})", R"({"pin":18})",
                            R"({"pin":-2})", R"({"pin":7})", R"({"pin":null})", R"({"events":4})",
                            R"({"events":-1})", R"({"sec":[20],"pin":99})"}) {
    const bool ok = !read(wrong, plan) && written(plan) == before;
    if (!ok) std::printf("taken: %s\n", wrong);
    refused &= ok;
  }
  check("wrong values: refused, nothing changes", refused);
  check("shorter list: the rest has the common time",
        read(R"({"sec":[7]})", plan) && plan.seconds[0] == 7 && plan.seconds[3] == 0);
}

}  // namespace

int main() {
  ownTimes();
  oneTurn();
  pinnedScreen();
  pinnedButGone();
  alertsFirst();
  outageEvent();
  mainsEvent();
  eventQueue();
  json();
  std::printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
