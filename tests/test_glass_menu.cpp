// The curtain, the list of screens and the battery window of the AMOLED
// board: what opens them, what closes them, and what a tap does.
#include "MiniGlassMenu.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace uspmini;

namespace {
/** The menu and what it is told. */
struct Glass {
  GlassMenu menu;
  MenuInput in;
  Glass() { in.now = 0xFFFFF000u; in.screens = 12; in.battery = true; }   // the time starts again soon

  MenuAction step() {
    in.now += 100;
    const MenuAction action = menu.update(in);
    in.gesture = {Gesture::None, 0, 0};
    return action;
  }
  MenuAction gesture(Gesture kind, int x = 240, int y = 240) {
    in.gesture = {kind, int16_t(x), int16_t(y)};
    return step();
  }
  MenuAction tap(const Area& a) { return gesture(Gesture::Tap, a.x + a.w / 2, a.y + a.h / 2); }
  bool shows(Layer layer) const { return menu.layer() == layer; }
};

void testScreen() {
  Glass g;
  assert(g.step().kind == MenuAction::None && g.menu.curtainHeight() == 0);
  assert(g.gesture(Gesture::Left).kind == MenuAction::Next);
  assert(g.gesture(Gesture::Right).kind == MenuAction::Previous);
  const MenuAction tap = g.gesture(Gesture::Tap, 100, 300);
  assert(tap.kind == MenuAction::Tap && kHomeWeatherArea.has(tap.x, tap.y));
  assert(g.gesture(Gesture::Up).kind == MenuAction::None && g.shows(Layer::None));
}

void testCurtain() {
  Glass g;
  g.in.finger = {true, 240, 150, 140};
  g.step();
  assert(g.shows(Layer::None) && g.menu.curtainHeight() == 140);   // it follows the finger
  g.in.finger = {true, 240, 479, 470};
  g.step();
  assert(g.menu.curtainHeight() == kCurtainHeight);
  g.in.finger = {};
  g.gesture(Gesture::PullTop);
  assert(g.shows(Layer::Curtain) && g.menu.curtainHeight() == kCurtainHeight);
  assert(g.tap(curtainTile(0)).kind == MenuAction::Night);
  assert(g.tap(curtainTile(1)).kind == MenuAction::Hold);
  assert(g.tap(curtainTile(2)).kind == MenuAction::Timer);
  assert(g.gesture(Gesture::Left).kind == MenuAction::None && g.shows(Layer::Curtain));
  assert(g.gesture(Gesture::Tap, 240, 440).kind == MenuAction::None && g.shows(Layer::None));
  g.gesture(Gesture::PullTop);
  g.gesture(Gesture::Up);
  assert(g.shows(Layer::None) && g.menu.curtainHeight() == 0);
}

void testLight() {
  Glass g;
  g.gesture(Gesture::PullTop);
  assert(g.gesture(Gesture::Tap, 240, 90).value == 50);
  g.in.finger = {true, 100, 90, 0};
  assert(g.step().kind == MenuAction::Light);
  g.in.finger = {true, 479, 200, 0};   // it may leave the slider
  assert(g.step().value == 100);
  g.in.finger = {true, 0, 90, 0};
  assert(g.step().value == GlassMenu::kDarkest);
  g.in.finger = {};
  assert(g.gesture(Gesture::Right).kind == MenuAction::None);
  // A finger that begins beside the slider does not change the light.
  g.in.finger = {true, 240, 300, 0};
  g.step();
  g.in.finger = {true, 240, 90, 0};
  assert(g.step().kind == MenuAction::None);
}

/** A window that could not be shown is closed: its parts take no tap. */
void testNotShown() {
  Glass g;
  g.gesture(Gesture::PullTop);
  g.menu.close();
  assert(g.shows(Layer::None) && g.menu.curtainHeight() == 0);
  assert(g.tap(curtainTile(2)).kind == MenuAction::Tap);   // a tap on the screen itself
  g.in.finger = {true, 100, 90, 0};
  assert(g.step().kind == MenuAction::None);
  g.in.finger = {};
  g.gesture(Gesture::PullTop);
  assert(g.tap(curtainTile(2)).kind == MenuAction::Timer);
}

void testScreens() {
  Glass g;
  g.gesture(Gesture::PullBottom);
  assert(g.shows(Layer::Screens) && g.menu.part() == 0);
  g.gesture(Gesture::Right);
  assert(g.menu.part() == 0);
  g.gesture(Gesture::Left);
  g.gesture(Gesture::Left);
  assert(g.menu.part() == 1);   // 12 screens: two parts
  const MenuAction chosen = g.tap(screenTile(2));
  assert(chosen.kind == MenuAction::Show && chosen.value == 11 && g.shows(Layer::None));
  g.gesture(Gesture::PullBottom);
  assert(g.menu.part() == 0);
  g.gesture(Gesture::Left);
  assert(g.tap(screenTile(3)).kind == MenuAction::None && g.shows(Layer::None));   // no such screen
  g.gesture(Gesture::PullBottom);
  g.gesture(Gesture::Down);
  assert(g.shows(Layer::None));
}

void testBattery() {
  Glass g;
  g.gesture(Gesture::PullTop);
  g.tap(kBatteryArea);
  assert(g.shows(Layer::Battery));
  g.gesture(Gesture::Tap);
  assert(g.shows(Layer::None));
  g.in.battery = false;
  g.gesture(Gesture::PullTop);
  g.tap(kBatteryArea);
  assert(g.shows(Layer::Curtain));
}

void testIdle() {
  Glass g;
  g.gesture(Gesture::PullTop);
  g.in.now += GlassMenu::kIdleMs - 200;
  g.step();
  assert(g.shows(Layer::Curtain));
  g.in.finger = {true, 240, 300, 0};   // a finger keeps it open
  g.step();
  g.in.finger = {};
  g.in.now += GlassMenu::kIdleMs - 200;
  g.step();
  assert(g.shows(Layer::Curtain));
  g.step();
  assert(g.shows(Layer::None));
}

/** Nothing may cover an alert. */
void testAlert() {
  for (const Gesture way : {Gesture::PullTop, Gesture::PullBottom}) {
    Glass g;
    g.gesture(way);
    g.in.calm = false;
    g.in.finger = {true, 240, 200, 190};
    g.step();
    assert(g.shows(Layer::None) && g.menu.curtainHeight() == 0);
    g.gesture(way);
    assert(g.shows(Layer::None) && g.menu.curtainHeight() == 0);
    assert(g.gesture(Gesture::Left).kind == MenuAction::Next);
  }
}
}  // namespace

int main() {
  testScreen();
  testCurtain();
  testLight();
  testNotShown();
  testScreens();
  testBattery();
  testIdle();
  testAlert();
  std::puts("glass menu tests passed");
}
