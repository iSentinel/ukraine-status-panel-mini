#pragma once
// Checks of the windows on the square glass: the curtain, the list of
// screens and the battery. Included by screen_cases.cpp, inside its unnamed
// namespace. A finger is moved, and the panel must do what it asks for; the
// pictures are compared with tests/square_screens.
#include "MiniGlassMenu.h"

/** A panel on a table, with a finger. */
struct Touched {
  Settings s;
  MiniMode m;

  explicit Touched(const char* lang = "uk") {
    world = FakeWorld();
    input = FakeInput();
    hostMillis = kStartMillis;   // the picture stands at the same place each time
    input.battery = {true, false, false, 74, 3920};
    powerScreen(s, PowerLayout::Bands, lang);
    show(s, kTimePageMask | kWeatherPageMask | kPowerPageMask | kCurrencyPageMask, lang);
    s.clock.miniAlertsOn = true;
    m.invalidate(s);
    m.service(s);
  }
  void finger(Gesture kind, int x = 240, int y = 240) {
    input.gesture = {kind, int16_t(x), int16_t(y)};
    m.service(s);
  }
  void tap(const Area& a) { finger(Gesture::Tap, a.x + a.w / 2, a.y + a.h / 2); }
};

bool expectThat(bool good, const char* what) {
  if (!good) std::printf("FAIL windows: %s\n", what);
  return good;
}

/** No memory for the screen below a window: nothing opens and no hidden part
 *  takes a tap. The memory is asked for again after a minute only, and then
 *  the window opens. Runs first: the panel keeps this memory for good. */
bool checkNoMemory() {
  Touched t;
  const auto screen = picture();
  hostHeap = HostHeap();
  hostHeap.failAt = 1;
  bool good = true;
  for (const Gesture way : {Gesture::PullTop, Gesture::PullBottom, Gesture::PullTop}) {
    t.finger(way);
    t.tap(curtainTile(2));
    t.tap(curtainTile(0));
    good = good && picture() == screen && t.m.page() == Page::Time;
  }
  good = expectThat(good && t.m.timer().phase == TimerPhase::Off && !world.night,
                    "a window without memory takes no tap") &
         expectThat(hostHeap.calls == 1, "the memory is asked for once a minute");
  wait(60);
  t.finger(Gesture::PullTop);
  t.tap(curtainTile(2));
  return expectThat(hostHeap.calls == 2 && picture() != screen && t.m.timer().phase == TimerPhase::Work,
                    "the curtain opens when there is memory again") && good;
}

/** The curtain in the picture folder, and the same picture after it. */
bool checkCurtain(const char* folder) {
  Touched t;
  const auto before = picture();
  input.finger = {true, 240, 200, 190};
  t.m.service(t.s);
  bool good = save(picture(), folder, "window-curtain-half-uk", "");
  input.finger = {};
  t.finger(Gesture::PullTop);
  good = save(picture(), folder, "window-curtain-uk", "") && good;
  t.tap(kLightArea);
  good = expectThat(input.light == 50, "a tap sets the brightness") && good;
  t.finger(Gesture::Up);
  return expectThat(picture() == before, "nothing of the curtain stays") && good;
}

bool checkTiles(const char* folder) {
  Touched t("en");
  t.finger(Gesture::PullTop);
  for (int i = 0; i < kCurtainTiles; ++i) t.tap(curtainTile(i));
  bool good = expectThat(world.night, "the night mode is on") &
              expectThat(t.m.timer().phase == TimerPhase::Work, "the timer runs");
  good = save(picture(), folder, "window-curtain-on-en", "") && good;
  t.tap(curtainTile(2));
  t.finger(Gesture::Up);
  wait(400);
  t.m.service(t.s);
  good = expectThat(t.m.page() == Page::Time, "a screen on hold stays") && good;
  t.finger(Gesture::Left);
  const Page held = t.m.page();
  wait(400);
  t.m.service(t.s);
  good = expectThat(held != Page::Time && t.m.page() == held, "a swipe changes the screen on hold") && good;
  t.finger(Gesture::PullTop);
  t.tap(curtainTile(1));
  t.finger(Gesture::Up);
  wait(400);
  t.m.service(t.s);
  return expectThat(t.m.page() != held, "the screens turn again") && good;
}

bool checkScreenList(const char* folder) {
  Touched t("ru");
  t.finger(Gesture::PullBottom);
  bool good = save(picture(), folder, "window-screens-ru", "");
  t.tap(screenTile(1));
  const Page second = t.m.page();
  t.finger(Gesture::Right);
  good = expectThat(second != Page::Time && t.m.page() == Page::Time, "a tile and a swipe back") && good;
  t.tap(kHomePowerArea);
  good = expectThat(t.m.page() == Page::Power, "a tap on the power tile") && good;
  t.finger(Gesture::Right);
  voltageScreen(t.s, ShellyType::Em1, "ru");
  strlcpy(t.s.clock.weather2Name, "Львів", sizeof(t.s.clock.weather2Name));
  t.s.clock.miniScreens = kPageMask;
  t.m.invalidate(t.s);
  t.finger(Gesture::PullBottom);
  good = save(picture(), folder, "window-screens-all-ru", "") && good;
  t.finger(Gesture::Left);
  return save(picture(), folder, "window-screens-all-second-ru", "") && good;
}

bool checkBattery(const char* folder) {
  Touched t;
  for (int i = 0; i < 96; ++i) {   // a day: the mains goes off for the last 5 hours
    const int left = 96 - i;
    input.battery = {true, left > 20, left > 60, uint8_t(left > 20 ? 100 - (left > 60 ? left - 60 : 0) : 60 + 2 * left), 3920};
    wait(15 * 60);
    t.m.service(t.s);
  }
  t.finger(Gesture::PullTop);
  t.tap(kBatteryArea);
  return save(picture(), folder, "window-battery-uk", "");
}

/** An alert closes every window at once, and none opens over it. */
bool checkAlertCloses() {
  bool good = true;
  for (const Gesture way : {Gesture::PullTop, Gesture::PullBottom}) {
    Touched t;
    t.finger(way);
    world.alert = Alert::Active;
    world.threats = Missile;
    t.m.service(t.s);
    const auto alert = picture();
    t.finger(way);
    good = expectThat(t.m.page() == Page::Alert && picture() == alert, "nothing covers an alert") && good;
    t.m.invalidate(t.s);
    t.m.service(t.s);
    good = expectThat(picture() == alert, "nothing of the window stays in the alert") && good;
  }
  return good;
}

/** The cards of the full-screen flip clock in the middle of their turn. */
bool checkFlipFace(const char* folder) {
  Touched t;
  flipClock(t.s, 1);
  show(t.s, kTimePageMask);
  t.m.invalidate(t.s);
  world.now += 59 - world.now % 60;
  t.m.service(t.s);
  wait(1);
  t.m.service(t.s);
  hostMillis += 200;
  t.m.service(t.s);
  const bool saved = save(picture(), folder, "flip-turning", "");
  hostMillis += 500;
  t.m.service(t.s);
  const auto done = picture();
  hostMillis += 100;
  t.m.service(t.s);
  return expectThat(picture() == done, "the cards come to rest") && saved;
}

/** All the checks of the square glass. */
bool checkWindows(const char* folder) {
  const bool good = checkNoMemory() && checkCurtain(folder) & checkTiles(folder) & checkScreenList(folder) &
                    checkBattery(folder) & checkAlertCloses() & checkFlipFace(folder);
  input = FakeInput();
  return good;
}
