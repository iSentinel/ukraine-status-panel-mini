// Host test of the screen brightness rules: the fade at sunrise and
// sunset, how it combines with night mode, the light sensor and the
// slider (src/SunTimes.cpp), and how a level is driven on the ESP8266
// (src/BacklightPlan.h).
//
// tests/test_place_sun.cpp checks the sunrise and sunset times themselves;
// this test starts from given times. Night mode's own window and its wait
// for a trusted clock live in Clock.cpp with the chip's clock and are not
// covered here.
//
// Build and run from the project folder (tools/run_host_tests.py does the
// same; tests/host_include stands in for the chip's <pgmspace.h>):
//   g++ -std=c++17 -I src -I tests/host_include tests/test_brightness.cpp -o /tmp/t
//   /tmp/t
#include <cstdio>
#include <initializer_list>
#include "SunTimes.cpp"
#include "BacklightPlan.h"

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void check(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// Seconds since midnight of a time of day.
constexpr int at(int hour, int minute, int second = 0) {
  return hour * 3600 + minute * 60 + second;
}

// A usual day: sunrise 07:00, sunset 17:00. Night level 20, day level 200,
// both fades one hour long.
const SunTimes kDay = {SUN_NORMAL, 7 * 60, 17 * 60};
const SunFade kFade = {20, 200, 60, 60};

// The fades start at sunrise and at sunset, never before, and reach
// exactly the day and the night level.
void fadeEnds() {
  check("night level just before sunrise", sunLevel(kDay, at(6, 59, 59), kFade) == 20);
  check("still the night level at sunrise", sunLevel(kDay, at(7, 0), kFade) == 20);
  check("day level when the sunrise fade ends", sunLevel(kDay, at(8, 0), kFade) == 200);
  check("day level at noon", sunLevel(kDay, at(12, 0), kFade) == 200);
  check("still the day level at sunset", sunLevel(kDay, at(17, 0), kFade) == 200);
  check("night level when the sunset fade ends", sunLevel(kDay, at(18, 0), kFade) == 20);
  check("night level at midnight", sunLevel(kDay, at(0, 0), kFade) == 20);
}

// During a fade the level only goes one way and stays between the two
// levels; half way it is below the plain middle (the eye's curve).
void fadeShape() {
  int before = sunLevel(kDay, at(7, 0), kFade);
  bool rising = true, falling = true;
  for (int s = at(7, 0); s <= at(8, 0); ++s) {
    const int now = sunLevel(kDay, s, kFade);
    rising = rising && now >= before && now >= 20 && now <= 200;
    before = now;
  }
  for (int s = at(17, 0); s <= at(18, 0); ++s) {
    const int now = sunLevel(kDay, s, kFade);
    falling = falling && now <= before && now >= 20 && now <= 200;
    before = now;
  }
  check("the sunrise fade only gets brighter", rising);
  check("the sunset fade only gets darker", falling);
  const int half = sunLevel(kDay, at(7, 30), kFade);
  check("half way the level is between the ends, below the plain middle",
        half > 20 && half < (20 + 200) / 2);
  check("both fades pass the same level half way", half == sunLevel(kDay, at(17, 30), kFade));
}

// Settings at their limits.
void fadeLimits() {
  const SunFade jump = {20, 200, 0, 0};
  check("no sunrise fade: a jump at sunrise", sunLevel(kDay, at(7, 0), jump) == 200);
  check("no sunset fade: a jump at sunset", sunLevel(kDay, at(17, 0), jump) == 20);
  const SunFade same = {90, 90, 60, 60};
  check("equal levels: always that level", sunLevel(kDay, at(7, 30), same) == 90);
  const SunFade above = {250, 100, 60, 60};
  check("a night level above the day level counts as the day level",
        sunLevel(kDay, at(3, 0), above) == 100 && sunLevel(kDay, at(12, 0), above) == 100);
  check("polar day: always the day level", sunLevel({SUN_POLAR_DAY, 0, 0}, at(3, 0), kFade) == 200);
  check("polar night: always the night level",
        sunLevel({SUN_POLAR_NIGHT, 0, 0}, at(12, 0), kFade) == 20);
}

// Unusual days: the sun sets after midnight (Reykjavik in June), and a
// night shorter than the sunset fade.
void unusualDays() {
  const SunTimes late = {SUN_NORMAL, 2 * 60 + 56, 3};   // 02:56 to 00:03
  check("a sunset after midnight: day level in the evening", sunLevel(late, at(23, 0), kFade) == 200);
  check("a sunset after midnight: day level at midnight", sunLevel(late, at(0, 0), kFade) == 200);
  const int night = sunLevel(late, at(0, 30), kFade);
  check("a short night: the fade is on its way down", night > 20 && night < 200);
  // The night is 2 h 53 min long, the sunset fade set to 4 hours: it must
  // still end at the next sunrise, not after it.
  const SunFade slow = {20, 200, 60, 240};
  check("a fade longer than the night ends at sunrise", sunLevel(late, at(2, 55, 59), slow) <= 21);
  check("and the new day starts from the night level", sunLevel(late, at(2, 56), slow) == 20);
}

// A day shorter than the sunrise fade (far north in winter): the screen
// never reaches the day level, never jumps, and is dark again one sunset
// fade after sunset.
void shortDay() {
  const SunTimes brief = {SUN_NORMAL, 11 * 60, 11 * 60 + 30};   // 11:00 to 11:30
  int highest = 0, before = sunLevel(brief, at(10, 59, 59), kFade);
  bool smooth = true;
  for (int s = at(11, 0); s <= at(12, 30); ++s) {
    const int now = sunLevel(brief, s, kFade);
    smooth = smooth && now - before <= 2 && before - now <= 2;
    if (now > highest) highest = now;
    before = now;
  }
  check("a short day: the level changes without jumps", smooth);
  check("a short day: brighter than the night, below the day level",
        highest > 20 && highest < 200);
  check("a short day: the night level one fade after sunset",
        sunLevel(brief, at(12, 30), kFade) == 20);
}

// Sun schedule and night mode at the same time: the owner's choice decides.
void nightAndSun() {
  check("night first: the night level wins", sunCombine(SUN_OVERLAP_NIGHT_FIRST, true, 10, 150) == 10);
  check("night first, brighter night level", sunCombine(SUN_OVERLAP_NIGHT_FIRST, true, 180, 150) == 180);
  check("sun first: night mode is ignored", sunCombine(SUN_OVERLAP_SUN_FIRST, true, 10, 150) == 150);
  check("darker: the lower of the two", sunCombine(SUN_OVERLAP_DARKER, true, 10, 150) == 10 &&
                                            sunCombine(SUN_OVERLAP_DARKER, true, 180, 150) == 150);
  for (int mode = 0; mode <= 2; ++mode)
    check("outside the night window the sun level is used",
          sunCombine(SunOverlap(mode), false, 10, 150) == 150);
}

// What decides the brightness, in order: a button press, the sun schedule
// (with night mode), night mode alone, the light sensor, the slider.
void order() {
  BrightnessInputs in{};
  in.sliderPct = 80; in.nightPct = 10; in.sunSteps = 150; in.ldrPct = 40;
  in.overlap = SUN_OVERLAP_DARKER;
  check("only the slider", resolveBrightness(in) == brightnessSteps(80));
  in.ldrOn = true;
  check("the light sensor comes before the slider", resolveBrightness(in) == brightnessSteps(40));
  in.nightActive = true;
  check("night mode comes before the light sensor", resolveBrightness(in) == brightnessSteps(10));
  in.sunValid = true;
  check("sun schedule with night mode: the darker one", resolveBrightness(in) == brightnessSteps(10));
  in.nightActive = false;
  check("sun schedule alone", resolveBrightness(in) == 150);
  in.wake = true;
  check("a button press lifts the screen to the slider level",
        resolveBrightness(in) == brightnessSteps(80));
}

// Energy saving on a low battery: an upper limit, except during an alert.
void saving() {
  BrightnessInputs in{};
  in.sliderPct = 80; in.nightPct = 5; in.savingPct = 10;
  check("the limit does nothing while saving is off", resolveBrightness(in) == brightnessSteps(80));
  in.saving = true;
  check("saving limits the slider", resolveBrightness(in) == brightnessSteps(10));
  in.sunValid = true; in.sunSteps = 150;
  check("saving limits the sun schedule", resolveBrightness(in) == brightnessSteps(10));
  in.sunValid = false; in.nightActive = true;
  check("saving never makes a darker night brighter", resolveBrightness(in) == brightnessSteps(5));
  in.savingPct = 0;
  check("a limit of 0 turns the backlight off", resolveBrightness(in) == 0);
  in.wake = true;
  check("an alert has its usual brightness", resolveBrightness(in) == brightnessSteps(80));
}

// Percent to steps, and the sun times kept for the day.
void helpers() {
  check("0, 50 and 100 percent", brightnessSteps(0) == 0 && brightnessSteps(50) == 127 &&
                                     brightnessSteps(100) == 255);
  check("over 100 percent counts as 100", brightnessSteps(200) == 255);
  SunCache kept{};
  const SunTimes first = sunCacheGet(kept, 50.45f, 30.52f, 2027, 3, 27, 120);
  sunCacheGet(kept, 50.45f, 30.52f, 2027, 3, 27, 120);
  check("the same day and place is worked out once", kept.computed == 1);
  // 28 March 2027: summer time starts in Kyiv, the offset becomes 180.
  const SunTimes summer = sunCacheGet(kept, 50.45f, 30.52f, 2027, 3, 28, 180);
  check("a new day is worked out again", kept.computed == 2);
  check("summer time moves the sunrise about an hour later",
        summer.rise - first.rise > 50 && summer.rise - first.rise < 65);
  sunCacheGet(kept, 49.84f, 24.03f, 2027, 3, 28, 180);
  check("another place is worked out again", kept.computed == 3);
  // Only the offset changes (the clock's zone was set to another one).
  const SunTimes lviv = sunCacheGet(kept, 49.84f, 24.03f, 2027, 3, 28, 180);
  const SunTimes moved = sunCacheGet(kept, 49.84f, 24.03f, 2027, 3, 28, 120);
  check("the same day and place with another offset is worked out again", kept.computed == 4);
  check("and the sunrise moves with the offset", lviv.rise - moved.rise == 60);
}

// How a level reaches the backlight pin, for both ways the pin is wired.
void backlight() {
  using namespace smalltv;
  for (const bool inverted : {false, true}) {
    const BacklightPlan dark = backlightPlan(0, inverted), lit = backlightPlan(255, inverted);
    check("fully dark is a fixed pin level", !dark.sigmaDelta && dark.level == inverted);
    check("fully lit is a fixed pin level", !lit.sigmaDelta && lit.level == !inverted);
    bool pulsed = true, ordered = true;
    int before = backlightPlan(1, inverted).duty;
    for (int steps = 1; steps <= 254; ++steps) {
      const BacklightPlan p = backlightPlan(uint8_t(steps), inverted);
      pulsed = pulsed && p.sigmaDelta && p.duty >= 1;
      ordered = ordered && (inverted ? p.duty <= before : p.duty >= before);
      before = p.duty;
    }
    check("every level in between is pulsed", pulsed);
    check("a brighter level never gives less light", ordered);
  }
  check("fixed plans compare by their level only",
        backlightPlanSame({false, true, 7}, {false, true, 9}) &&
            !backlightPlanSame({false, true, 7}, {false, false, 7}));
  check("pulsed plans compare by their duty only",
        backlightPlanSame({true, true, 7}, {true, false, 7}) &&
            !backlightPlanSame({true, true, 7}, {true, true, 8}));
}

}  // namespace

int main() {
  fadeEnds();
  fadeShape();
  fadeLimits();
  unusualDays();
  shortDay();
  nightAndSun();
  order();
  saving();
  helpers();
  backlight();
  std::puts(failed ? "SOME CHECKS FAILED" : "PASS: sun fades, night mode overlap, order, energy saving, backlight plan");
  return failed ? 1 : 0;
}
