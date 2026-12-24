// Exercise the transient LCD slot together with normal rotation and alerts.
#define USP_MINI_AIDA64 1
#include "MiniAida64Display.h"
#include "MiniScreenOrder.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

static void rotation() {
  Rotation r;
  const uint16_t regular = kTimePageMask | kWeatherPageMask;
  const uint16_t live = regular | kAida64LiveMask;
  assert(savedScreens(live) == regular && visibleScreens(live) == regular);
  assert(screenCount(live) == 3 && screenAt(live, 2) == Page::Aida64);
  assert(r.update(0, regular, 5, false) == Page::Time);
  assert(r.update(5000, regular, 5, false) == Page::Weather);
  assert(r.update(7000, live, 5, false) == Page::Weather);
  assert(r.update(10000, live, 5, false) == Page::Aida64);
  assert(r.update(10001, regular, 5, false) == Page::Time);
  assert(!r.show(10002, regular, Page::Aida64));
  Page page;
  assert(pageByName("aida64", page) && page == Page::Aida64);
  assert(r.show(10003, live, page));
  assert(r.update(10004, live, 5, true) == Page::Alert);
  assert(!r.show(10004, live, page));
  assert(r.update(10005, live, 5, false) == Page::Time);
  assert(r.update(15005, live, 5, false) == Page::Weather);
  const auto alert = rotationScreens(live, Alert::Active, false, true);
  assert(r.update(20005, alert, 5, false) == Page::Alert);
  assert(r.update(25005, alert, 5, false) == Page::Aida64);
  assert(r.update(30005, live, 5, false) == Page::Time);
}

/** Read a saved screen order from its JSON list. */
static ScreenOrder savedOrder(const char* text) {
  JsonDocument doc;
  assert(!deserializeJson(doc, text));
  ScreenOrder order = 0;
  assert(readScreenOrder(doc.as<JsonVariantConst>(), order));
  return order;
}

// An order the owner arranged on a firmware without the PC screen (14
// slots) keeps every screen in its place; the PC screen and the alert map
// go last.
static void legacyOrder() {
  const uint8_t legacy[] = {9, 8, 7, 4, 6, 5, 3, 10, 1, 0, 11, 13, 12, 15};
  const ScreenOrder order = savedOrder("[9,8,7,4,6,5,3,10,1,0,11,13,12,15]");
  for (unsigned i = 0; i < 14; ++i) assert(screenId(order, i) == legacy[i]);
  assert(screenId(order, 14) == 2 && screenId(order, 15) == 14 && kOrderSize == 16);
  // Saved again by this firmware, the list reads back unchanged.
  JsonDocument doc;
  writeScreenOrder(doc.to<JsonArray>(), order);
  ScreenOrder again = 0;
  assert(doc.as<JsonArrayConst>().size() == 16);
  assert(readScreenOrder(doc.as<JsonVariantConst>(), again) && again == order);
  // The place the owner then gives the PC screen is kept as well.
  const ScreenOrder moved = savedOrder("[9,2,8,7,4,6,5,3,10,1,0,11,13,12,15]");
  assert(screenId(moved, 1) == 2 && screenId(moved, 0) == 9);
}

// "Show in rotation" switched off and on again (Aida64Settings::inRotation
// decides whether the live bit is set, MiniMode::readPage()): the screen
// leaves the rotation, the other screens keep their order, and it comes
// back in the place the saved order gives it.
static void rotationSwitch() {
  const ScreenOrder order = savedOrder("[9,2,8,7,4,6,5,3,10,1,0,11,13,12,15]");
  const uint16_t regular = kFuelPageMask | kTimePageMask;
  const uint16_t live = regular | kAida64LiveMask;
  const auto none = ScreenAction::None;
  Rotation r;
  assert(r.update(0, live, 5, false, none, order) == Page::Fuel);
  assert(r.update(5000, live, 5, false, none, order) == Page::Aida64);
  // Switched off while it is shown: the next screen comes at once.
  assert(r.update(6000, regular, 5, false, none, order) == Page::Time);
  assert(r.update(11000, regular, 5, false, none, order) == Page::Fuel);
  assert(r.update(16000, regular, 5, false, none, order) == Page::Time);
  // Switched on again: back between the fuel and the clock screens.
  assert(r.update(21000, live, 5, false, none, order) == Page::Fuel);
  assert(r.update(26000, live, 5, false, none, order) == Page::Aida64);
  assert(r.update(31000, live, 5, false, none, order) == Page::Time);
  // The switch never reaches the saved screens of the settings.
  assert(savedScreens(live) == regular);
}

// The "priority PC screen" (Aida64Settings::priority): with fresh readings
// the PC screen replaces any screen of the rotation, but never the alert
// screen, and nothing changes with the box off or without fresh readings.
static void priorityScreen() {
  assert(pcScreenFirst(Page::Time, true, true) == Page::Aida64);
  assert(pcScreenFirst(Page::Fuel, true, true) == Page::Aida64);
  assert(pcScreenFirst(Page::Aida64, true, true) == Page::Aida64);
  assert(pcScreenFirst(Page::Alert, true, true) == Page::Alert);
  assert(pcScreenFirst(Page::Time, true, false) == Page::Time);
  assert(pcScreenFirst(Page::Time, false, true) == Page::Time);
  // With the priority alert screen the rotation answers "alert" at once,
  // also when the PC screen is not one of its screens.
  Rotation r;
  const Page alarm = r.update(0, kTimePageMask, 5, interruptRotation(Alert::Active, true));
  assert(pcScreenFirst(alarm, true, true) == Page::Alert);
  // Alert in the rotation, priority alert screen off: the alert keeps its
  // turn and the PC screen fills the turns of the other screens.
  const uint16_t mask = rotationScreens(kTimePageMask, Alert::Active, false, true);
  Rotation turn;
  bool alert = false, pc = false;
  for (uint32_t at = 0; at < 20000; at += 5000) {
    const Page shown = pcScreenFirst(turn.update(at, mask, 5, false), true, true);
    alert |= shown == Page::Alert;
    pc |= shown == Page::Aida64;
    assert(shown == Page::Alert || shown == Page::Aida64);
  }
  assert(alert && pc);
  // The readings stop: the rotation goes on with its own screens from
  // the place it kept, and takes the PC screen again when they return.
  const uint16_t two = kFuelPageMask | kTimePageMask;
  const ScreenOrder order = savedOrder("[9,2,8,7,4,6,5,3,10,1,0,11,13,12,15]");
  const auto none = ScreenAction::None;
  Rotation back;
  assert(pcScreenFirst(back.update(0, two | kAida64LiveMask, 5, false, none, order), true, true) == Page::Aida64);
  assert(pcScreenFirst(back.update(20000, two, 5, false, none, order), true, false) != Page::Aida64);
  const Page next = pcScreenFirst(back.update(25000, two, 5, false, none, order), true, false);
  assert(next == Page::Fuel || next == Page::Time);
  assert(pcScreenFirst(back.update(30000, two | kAida64LiveMask, 5, false, none, order), true, true) == Page::Aida64);
}

static void values() {
  Aida64Sample sample{{0, -25, 1080, 10000, 4900, 1610, 0}, 127};
  const char* expected[] = {"0%", "-0.25 °C", "10.80 W", "100%", "49 °C",
                            "16.10 KB/s", "0 KB/s"};
  char out[24];
  for (unsigned i = 0; i < kAidaRows; ++i) {
    aidaValue(sample, i, out);
    assert(!strcmp(out, expected[i]));
    assert(!aidaRowChanged(sample, sample, i));
  }
  auto partial = sample;
  partial.valid &= ~1u;
  partial.values[5] = 100;
  assert(aidaRowChanged(sample, partial, 0));
  assert(!aidaRowChanged(sample, partial, 1));
  assert(aidaRowChanged(sample, partial, 5));
  aidaValue(partial, 0, out);
  assert(!strcmp(out, "-"));
  partial.values[6] = 99999;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "999.99 KB/s"));
  partial.values[6] = 100000;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "1 MB/s"));
  partial.values[6] = 1052860;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "10.53 MB/s"));
  // Check every fractional value and both signs against the reference format.
  for (int32_t raw = -1000; raw <= 1000; ++raw) {
    partial.values[1] = raw;
    const unsigned magnitude = raw < 0 ? unsigned(-raw) : unsigned(raw);
    char reference[24];
    if (magnitude % 100)
      std::snprintf(reference, sizeof(reference), "%s%u.%02u °C",
                    raw < 0 ? "-" : "", magnitude / 100, magnitude % 100);
    else
      std::snprintf(reference, sizeof(reference), "%s%u °C",
                    raw < 0 ? "-" : "", magnitude / 100);
    aidaValue(partial, 1, out);
    assert(!strcmp(out, reference));
  }
  partial.values[6] = INT32_MAX;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "21.47 GB/s"));
}

// The cards show whole numbers: rounding, the "changed" check that saves
// redrawing, and the limits of the yellow and red levels.
static void wholeNumbers() {
  Aida64Sample sample{{749, 750, -50, -49, -151, 6999, 7000}, 127};
  const int expected[] = {7, 8, -1, 0, -2, 70, 70};
  for (unsigned i = 0; i < kAidaRows; ++i) assert(aidaWhole(sample, i) == expected[i]);
  auto next = sample;
  next.values[0] = 701;   // 7.49 % and 7.01 % are both drawn as 7 %
  assert(aidaRowChanged(sample, next, 0) && !aidaWholeChanged(sample, next, 0));
  next.values[0] = 750;
  assert(aidaWholeChanged(sample, next, 0));
  next.valid &= ~2u;      // a reading that went missing is a change
  assert(aidaWholeChanged(sample, next, 1) && !aidaWholeChanged(sample, next, 4));
  Aida64Limits limits;
  for (unsigned kind = 0; kind < kAidaLimitCount; ++kind)
    assert(aidaLimitsValid(kind, limits.warn[kind], limits.high[kind]));
  assert(aidaLevel(limits, kAidaLimitLoad, 69) == 0 && aidaLevel(limits, kAidaLimitLoad, 70) == 1);
  assert(aidaLevel(limits, kAidaLimitLoad, 89) == 1 && aidaLevel(limits, kAidaLimitLoad, 90) == 2);
  assert(aidaLevel(limits, kAidaLimitCpu, -5) == 0 && aidaLevel(limits, kAidaLimitGpu, 88) == 2);
  limits.warn[kAidaLimitDrive] = 40;
  limits.high[kAidaLimitDrive] = 45;
  assert(aidaLevel(limits, kAidaLimitDrive, 44) == 1 && aidaLevel(limits, kAidaLimitDrive, 45) == 2);
  assert(!aidaLimitsValid(kAidaLimitLoad, 70, 101) && aidaLimitsValid(kAidaLimitCpu, 70, 150));
  assert(!aidaLimitsValid(kAidaLimitCpu, 0, 50) && !aidaLimitsValid(kAidaLimitCpu, 80, 80));
}

int main() {
  rotation();
  legacyOrder();
  rotationSwitch();
  priorityScreen();
  values();
  wholeNumbers();
  std::puts("PASS AIDA64 display, freshness transitions and alert priority");
}
