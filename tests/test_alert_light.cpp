// The light of the AMOLED during an alert: bright while it is news, then
// slowly down, never too dark to read.
#include "../src/MiniAlertLight.h"
#include <cassert>
#include <cstdio>

using uspmini::AlertLight;

namespace {
constexpr uint32_t kStart = 0xFFFFF000u;   // the time starts again soon
constexpr uint32_t kBright = AlertLight::kBrightMs, kFaded = kBright + uspmini::RestTimer::kFadeMs;
constexpr uint8_t kFull = 200;

/** An alert that began at kStart. */
struct Alarm {
  AlertLight light;
  Alarm() { light.update(kStart, true, 1); }
  uint8_t at(uint32_t later, uint8_t usual = kFull, uint8_t threats = 1) {
    light.update(kStart + later, true, threats);
    return light.steps(kStart + later, kFull, usual);
  }
};

void testLongAlert() {
  Alarm alarm;
  assert(alarm.at(0) == kFull && alarm.at(kBright - 1) == kFull && !alarm.light.rests());
  uint8_t before = alarm.at(kBright);
  assert(before == kFull && alarm.light.rests());
  for (uint32_t ms = 1000; ms <= uspmini::RestTimer::kFadeMs; ms += 1000) {
    const uint8_t now = alarm.at(kBright + ms);
    assert(now <= before && before - now <= 5);   // no jump
    before = now;
  }
  assert(before == AlertLight::kMost);
}

/** At night, and with a light the owner has made low. */
void testLowLight() {
  Alarm alarm;
  assert(alarm.at(kFaded, 40) == 40);
  assert(alarm.at(kFaded, 0) == AlertLight::kLeast);   // the night mode switches the screen off
  assert(alarm.light.steps(kStart + kFaded, 20, 60) == 20);   // never brighter than before
}

void testNews() {
  Alarm alarm;
  alarm.at(kFaded);
  assert(alarm.at(kFaded + 1, kFull, 3) == kFull);   // one more kind of threat
  assert(alarm.at(2 * kFaded + 1, kFull, 3) == AlertLight::kMost);
  assert(alarm.at(2 * kFaded + 2, kFull, 1) == AlertLight::kMost);   // one less is no news
  assert(alarm.at(2 * kFaded + 3, kFull, 3) == kFull);
  Alarm touched;
  touched.at(kFaded);
  touched.light.brighten(kStart + kFaded);
  assert(touched.at(kFaded + 1000) == kFull);
}

void testNextAlert() {
  Alarm alarm;
  alarm.at(kFaded);
  alarm.light.update(kStart + kFaded + 1, false, 0);
  assert(!alarm.light.rests());
  assert(alarm.at(kFaded + 2) == kFull);
}

/** millis() begins again after 49 days: a long alert stays dim. */
void testCounter() {
  Alarm alarm;
  alarm.at(kFaded);
  alarm.light.update(kStart + 10, true, 1);
  assert(alarm.light.rests());
}
}  // namespace

int main() {
  testLongAlert();
  testLowLight();
  testNews();
  testNextAlert();
  testCounter();
  std::puts("alert light tests passed");
}
