// Battery: registers of the AXP2101, the last 24 hours, the remaining time.
#include "MiniBattery.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

static BatteryState on(bool external, uint8_t percent) {
  return batteryState(external ? 0x28 : 0x08, external ? 0x20 : 0x48, 0x0F, 0x50, percent);
}

static void testRegisters() {
  const BatteryState usb = on(true, 82);
  assert(usb.present && usb.external && usb.charging && usb.percent == 82);
  assert(usb.millivolts == 3920);
  const BatteryState alone = on(false, 74);
  assert(alone.present && !alone.external && !alone.charging);
  assert(!batteryState(0x20, 0, 0x0F, 0x50, 82).present);     // no battery, USB only
  assert(batteryState(0x20, 0, 0x0F, 0x50, 82).external);
  assert(!batteryState(0x08, 0, 0x0F, 0x50, 255).present);    // failed reading
  assert(batteryState(0x08, 0, 0xEF, 0x50, 82).millivolts == 3920);   // only 13 bits count
}

static void testDay() {
  BatteryDay day;
  assert(day.count() == 0 && day.at(0) == BatteryDay::kUnknown);
  uint32_t now = 0xFFFF0000u;
  for (int i = 0; i < 100; ++i, now += BatteryDay::kStepMs) {
    day.note(now, on(true, uint8_t(i)));
    day.note(now + 1000, on(true, 100));   // too early: not kept
  }
  assert(day.count() == 96 && day.at(0) == 4 && day.at(95) == 99);
  day.note(now, BatteryState{});
  assert(day.at(95) == BatteryDay::kUnknown);
}

static void testRun() {
  BatteryRun run;
  uint32_t now = 0xFFFF0000u;
  run.note(now, on(true, 100));
  assert(!run.running() && run.minutes() == 0 && run.minutesLeft() == -1);
  run.note(now, on(false, 100));
  run.note(now + 5 * 60000, on(false, 95));
  assert(run.running() && run.minutesLeft() == -1);           // too early
  run.note(now + 40 * 60000, on(false, 98));
  assert(run.minutesLeft() == -1);                            // fell too little
  run.note(now + 40 * 60000, on(false, 80));
  assert(run.minutes() == 40 && run.minutesLeft() == 160);    // 20 % in 40 minutes
  run.note(now + 41 * 60000, on(true, 80));
  assert(!run.running() && run.minutesLeft() == -1);
}

int main() {
  testRegisters();
  testDay();
  testRun();
  std::puts("PASS: battery registers, 24 hours and remaining time");
}
