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
    s.setDefaults();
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

/** A long alert gets dimmer and has few bright points; a touch and a new
 *  threat bring the light back. Without a connection a night stays dim. */
bool checkLongAlert(const char* folder) {
  constexpr uint8_t kBright = 140, kNight = 30;
  Touched t("uk");
  const auto light = [&](int seconds) {
    wait(seconds);
    t.m.service(t.s);
    return t.m.glassSteps(kBright, kNight);
  };
  kyivAlert(Missile | Drone);
  bool good = expectThat(light(1) == kBright && light(290) == kBright, "an alert begins bright");
  good = expectThat(light(60) == kNight, "a long alert gets dim") && good;
  light(1);
  good = save(picture(), folder, "window-alert-long-uk", "") && good;
  t.finger(Gesture::Tap);
  good = expectThat(light(1) == kBright && light(360) == kNight, "a touch brings the light for a while") && good;
  kyivAlert(Missile | Drone | Ballistic);
  good = expectThat(light(1) == kBright, "a new threat brings the light") && good;
  light(360);
  world.alert = Alert::Clear;
  good = expectThat(light(1) == kNight && t.m.glassSteps(kBright, 0) == 0, "the usual light after the alert") && good;
  light(3600);
  world.alert = Alert::Active;   // the same threats as before
  good = expectThat(light(1) == kBright && light(290) == kBright && light(60) == kNight,
                    "the next alert has its own five minutes") && good;
  world.alert = Alert::Unknown;
  return expectThat(light(1) == kNight, "no connection is no reason for a bright night") && good;
}

/** The same screen without a touch gets dimmer, and the line "no alert" too.
 *  A touch or another screen brings the light back. The night clock moves. */
bool checkRest(const char* folder) {
  constexpr uint8_t kUsual = 150, kLess = 100;
  Touched t("uk");
  show(t.s, kTimePageMask);
  t.m.invalidate(t.s);
  const auto light = [&](int seconds) {
    wait(seconds);
    t.m.service(t.s);
    return t.m.glassSteps(255, kUsual);
  };
  light(1);
  bool good = expectThat(light(1700) == kUsual && light(160) == kLess, "a screen nobody touches gets dim");
  good = save(picture(), folder, "window-quiet-uk", "") && good;
  t.finger(Gesture::Tap);
  good = expectThat(t.m.glassSteps(255, kUsual) == kUsual && light(1900) == kLess, "a touch brings the light") && good;
  show(t.s, kCurrencyPageMask);
  good = expectThat(light(1) == kUsual, "another screen brings the light") && good;
  show(t.s, kTimePageMask);
  world.night = true;
  light(1);
  const auto night = picture();
  light(60);
  return save(picture(), folder, "window-night-moved-uk", "") &
         expectThat(picture() != night, "the night clock moves") && good;
}

/** The dim line "no alert" ends at once with the first news, also when
 *  nothing else on the screen changes in that minute. */
bool checkQuietEnds() {
  const auto weather = [](Alert alert, bool touch) {
    Touched t("uk");
    show(t.s, kWeatherPageMask);
    t.m.invalidate(t.s);
    for (const int seconds : {1, 400, 20}) {
      wait(seconds);
      t.m.service(t.s);
    }
    const auto dim = picture();
    world.alert = alert;
    t.finger(touch ? Gesture::Up : Gesture::None);
    const auto first = picture();
    t.m.invalidate(t.s);
    t.m.service(t.s);
    return first != dim && first == picture();
  };
  return expectThat(weather(Alert::Unknown, false), "an unknown alert is bright at once") &
         expectThat(weather(Alert::Clear, true), "a touch lights the line at once") &
         expectThat(!weather(Alert::Clear, false), "without news it stays dim");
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

/** The reminder of medicines: boxes to tick, buttons, and what is saved. */
const char* const kDoses =
    "1111111 2026-12-01 00:00 ---------- 14:20 Вітамін D|1 таблетка після їжі\n"
    "1111111 2026-12-01 00:00 ---------- 14:20 Магній|1 капсула\n"
    "1111111 2026-12-01 00:00 ---------- 13:00 Омега-3|2 капсули\n";
struct Reminded : Touched {
  explicit Reminded(const char* lang, const char* list = kDoses) : Touched(lang) {
    m.clearDoses();
    s.clock.miniMeds = list;
    later(10);
  }
  void later(int seconds) {
    wait(seconds);
    m.service(s);
  }
  void tick(int i, int count = 3) { tap(doseArea(i, count)); }
  /** Lines of the file that begin with `letter`. */
  static int saved(char letter) {
    const std::string& file = LittleFS.files["/meds.txt"];
    int lines = 0;
    for (size_t at = 0; (at = file.find(std::string("\n") + letter + ' ', at)) != std::string::npos; ++at) ++lines;
    return lines;
  }
};

/** What is shown `seconds` after the start when nothing was touched. */
std::vector<uint16_t> usualAfter(int seconds) {
  Touched t("uk");
  wait(seconds);
  t.m.service(t.s);
  return picture();
}

/** Ticks are saved some seconds after the last touch, the buttons are for
 *  the other doses, and then the usual screen is back. */
bool checkDoseTicks(const char* folder) {
  Reminded t("uk");
  bool good = save(picture(), folder, "window-doses-uk", "");
  t.tick(0);
  t.tick(1);
  t.tick(1);   // a wrong touch is taken back
  good = expectThat(t.saved('T') == 0, "a tick is not saved at once") && good;
  good = save(picture(), folder, "window-doses-ticked-uk", "") && good;
  t.later(4);
  good = expectThat(t.saved('T') == 0, "a tick waits for five seconds") && good;
  world.alertCheckSoon = true;
  t.later(1);
  good = expectThat(t.saved('T') == 0, "the alert check comes before the file") && good;
  world.alertCheckSoon = false;
  t.later(1);
  good = expectThat(t.saved('T') == 1, "the tick is saved once") && good;
  t.tick(0);
  t.finger(Gesture::Left);
  t.tap(kSkipArea);
  t.later(5);
  t.later(1);
  t.later(1);
  return expectThat(t.saved('T') == 1 && t.saved('S') == 2, "the button is for the other doses") &
         expectThat(picture() == usualAfter(23), "the usual screen is back") && good;
}

/** Five doses: the fifth comes when the four before it are answered. */
bool checkManyDoses(const char* folder) {
  Reminded t("ru", "1111111 2026-12-01 00:00 ---------- 14:20 Аспирин|100 мг\n"
                   "1111111 2026-12-01 00:00 ---------- 14:20 Магний B6|2 таблетки\n"
                   "1111111 2026-12-01 00:00 ---------- 14:20 Цинк|1 таблетка\n"
                   "1111111 2026-12-01 00:00 ---------- 14:20 Витамин C|500 мг\n"
                   "1111111 2026-12-01 00:00 ---------- 14:20 Железо|1 капсула\n");
  t.tick(2, 4);
  t.tap(kLaterArea);
  bool good = save(picture(), folder, "window-doses-later-ru", "");
  t.later(5);
  for (int i = 0; i < 4; ++i) t.later(1);
  good = expectThat(t.saved('T') == 1 && t.saved('S') == 0, "'later' is not in the file") && good;
  return save(picture(), folder, "window-doses-last-ru", "") && good;
}

/** Hidden names, a full flash, and an alert above the reminder. */
bool checkDosesAlert(const char* folder) {
  Reminded t("en");
  t.s.clock.miniMedsPrivate = true;
  LittleFS.writeLimit = 0;
  t.tick(0);
  t.later(5);
  bool good = save(picture(), folder, "window-doses-failed-en", "");
  LittleFS.writeLimit = SIZE_MAX;
  t.later(5);
  good = expectThat(t.saved('T') == 1, "the answer is saved when the flash works again") && good;
  t.tick(1);
  const auto reminder = picture();
  world.alert = Alert::Active;
  t.later(1);
  good = expectThat(t.m.page() == Page::Alert && picture() != reminder, "the alert covers the reminder") && good;
  t.tick(2);
  t.later(5);
  good = expectThat(t.saved('T') == 2, "only the tick before the alert is saved") && good;
  world.alert = Alert::Clear;
  for (int i = 0; i < 3; ++i) t.later(10);
  t.tick(0, 1);   // the last dose is alone on the page now
  t.later(5);
  return expectThat(t.saved('T') == 3, "the reminder is back after the alert") && t.m.clearDoses() && good;
}

/** The settings page comes between a touch and its saving: an answer there,
 *  a cleared history, another list. The older touch must not win. */
bool checkDosesFromPage() {
  Reminded t("uk");
  t.tap(kSkipArea);
  const uint32_t plan = kMedsDay + 13 * 60;
  bool good = expectThat(t.m.answerDose(t.s.clock, plan, "Омега-3", DoseState::Taken) == 200, "the page answers");
  for (int i = 0; i < 8; ++i) t.later(1);
  good = expectThat(t.saved('T') == 1 && t.saved('S') == 2, "the answer of the page stays") && good;
  good = expectThat(t.m.answerDose(t.s.clock, plan, "Омега-3", DoseState::Skipped) == 200 && t.saved('S') == 3,
                    "a saved answer can be changed on the page") && good;
  for (const bool anotherList : {false, true}) {
    Reminded u("uk");
    u.tick(0);
    world.alert = Alert::Active;   // the reminder is covered
    u.later(1);
    if (anotherList) ++u.s.clock.miniMedsList;
    else u.m.clearDoses();
    for (int i = 0; i < 8; ++i) u.later(1);
    good = expectThat(u.saved('T') == 0, "no touch of before is saved") && good;
    world.alert = Alert::Clear;
    u.later(1);
    u.later(10);
    u.tick(0);
    for (int i = 0; i < 6; ++i) u.later(1);
    good = expectThat(u.saved('T') == 1, "the reminder comes again and takes a tick") && good;
  }
  return good;
}

/** All the checks of the square glass. */
/** Short parts of the day on a band, drawn on a whole screen. */
struct ShortParts {
  uint32_t screens;
  Area band;   // before the small movement of the picture

  std::vector<uint16_t> draw(const std::vector<PowerInterval>& plan) const {
    Touched t("uk");
    show(t.s, screens);
    world.power.today.count = uint8_t(plan.size());
    std::copy(plan.begin(), plan.end(), world.power.today.slots);
    t.m.invalidate(t.s);
    t.m.service(t.s);
    return picture();
  }
  /** The same points in the rows of the band, from `left` up to `right`? */
  bool same(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int left, int right) const {
    const auto moved = uspmini::pixelShift(hostMillis / 60000);
    for (int y = band.y + moved.y; y < band.y + moved.y + band.h; ++y) {
      const int row = y * Arduino_GFX::kWidth + moved.x;
      if (!std::equal(&a[row + left], &a[row + right], &b[row + left])) return false;
    }
    return true;
  }
  /** Part `cut` of the plan has points of its colour, and nothing is drawn
   *  beside the band. */
  bool good(std::vector<PowerInterval> plan, size_t cut) const {
    const int end = band.x + band.w;
    const auto empty = draw({});
    plan[cut].kind = PowerSlot::Off;
    const auto off = draw(plan);
    plan[cut].kind = PowerSlot::Possible;
    const auto maybe = draw(plan);
    return !same(off, maybe, band.x, end) && same(off, empty, end, end + 10) && same(off, empty, band.x - 6, band.x);
  }
};

/** A cut of a few minutes is seen on the band of the day: between hours
 *  nobody knows about, and with other short parts before midnight. */
bool checkShortCut() {
  constexpr auto kOn = PowerSlot::NotPlanned;
  const ShortParts home = {kTimePageMask | kPowerPageMask, {262, 366, 184, 18}};
  const ShortParts power = {kPowerPageMask, {24, 232, 432, 34}};
  bool good = true;
  for (const ShortParts& parts : {home, power}) {
    for (const int minutes : {1, 5, 15, 30})
      good = expectThat(parts.good({{600, uint16_t(600 + minutes), kOn}}, 0), "a short cut is seen") && good;
    for (size_t cut = 0; cut < 3; ++cut)
      good = expectThat(parts.good({{1437, 1438, kOn}, {1438, 1439, kOn}, {1439, 1440, kOn}}, cut),
                        "a cut before midnight is seen inside the band") && good;
    good = expectThat(parts.good({{540, 600, kOn}, {600, 601, kOn}, {601, 720, kOn}}, 1),
                      "a cut between long parts is seen") && good;
  }
  return good;
}

bool checkWindows(const char* folder) {
  const bool good = checkNoMemory() && checkCurtain(folder) & checkTiles(folder) & checkScreenList(folder) &
                    checkBattery(folder) & checkAlertCloses() & checkLongAlert(folder) & checkRest(folder) & checkQuietEnds() &
                    checkShortCut() &
                    checkFlipFace(folder) &
                    checkDoseTicks(folder) & checkManyDoses(folder) & checkDosesAlert(folder) &
                    checkDosesFromPage();
  input = FakeInput();
  return good;
}
