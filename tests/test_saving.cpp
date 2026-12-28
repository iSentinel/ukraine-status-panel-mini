// Checks when the panel saves energy (src/MiniSaving.h) on a computer.
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_saving.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include "MiniPollPolicy.h"
#include "MiniSaving.h"

using namespace uspmini;

namespace {

int failed = 0;

/** Prints one check and counts it when it failed. */
void check(const char* name, bool ok) {
  std::printf("%-62s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) ++failed;
}

/** One panel that saves below `below` percent, at the time `now`. */
struct Panel {
  uint8_t below = 30;
  uint32_t now = 1000;
  PowerSaving saving;
  Saving with(int charge, bool night = false) {
    saving.update(night, below, charge, now);
    return saving.state();
  }
};

void night() {
  Panel p;
  p.below = 0;
  check("off without a reason", p.with(kNoCharge) == Saving::Off && !p.saving.on());
  check("on at night", p.with(kNoCharge, true) == Saving::Night && p.saving.on());
  check("off in the morning at once", p.with(kNoCharge) == Saving::Off);
  check("the battery is ignored when not chosen", p.with(1) == Saving::Off);
}

void battery() {
  Panel p;
  check("off at the chosen charge", p.with(30) == Saving::Off);
  check("on below it", p.with(29) == Saving::Battery);
  check("still on a little above it", p.with(34) == Saving::Battery);
  check("off with the margin reached", p.with(35) == Saving::Off);
  check("not on again above the chosen charge", p.with(31) == Saving::Off);
  check("a low battery wins over the night", p.with(10, true) == Saving::Battery);
  check("the night stays when the battery is charged", p.with(90, true) == Saving::Night);
  p.with(0);
  p.below = 0;
  check("off when the owner switches it off", p.with(0) == Saving::Off);
  p.below = 90;
  p.with(50);
  check("a full battery always ends the saving", p.with(100) == Saving::Off);
}

void unknownCharge() {
  Panel p;
  check("an unknown charge never starts the saving", p.with(kNoCharge) == Saving::Off);
  check("the charge is reported as not known", p.saving.charge() == kNoCharge);
  p.now = UINT32_MAX - 1000;   // millis() starts again from 0 soon
  p.with(20);
  p.now += kChargeHoldMs - 1;
  check("the saving stays on for a while without news", p.with(kNoCharge) == Saving::Battery);
  p.now += 1;
  check("and then ends", p.with(kNoCharge) == Saving::Off);
  check("news of a low battery start it again", p.with(20) == Saving::Battery);
}

void choices() {
  check("charges the owner may choose", validSavingCharge(0) && validSavingCharge(5) &&
      validSavingCharge(90) && !validSavingCharge(4) && !validSavingCharge(91) && !validSavingCharge(-1));
  check("levels the owner may choose", validSavingLevel(0) && validSavingLevel(100) &&
      !validSavingLevel(-1) && !validSavingLevel(101));
}

void downloads() {
  uint8_t errors = 0;
  const uint32_t weather = weatherRetryDelay(200, "", errors);
  check("usual pauses without saving", savingDelay(weather, true, false) == weather);
  check("twice as long while saving", savingDelay(weather, true, true) == 2 * weather);
  check("an error is tried again as soon as always", savingDelay(60000, false, true) == 60000);
  check("the weather is still fresh when it is asked again", 2 * weather < kWeatherFreshMs);
}

}  // namespace

int main() {
  night();
  battery();
  unknownCharge();
  choices();
  downloads();
  std::printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
