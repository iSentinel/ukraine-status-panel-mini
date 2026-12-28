// The start of the SDC2 installer (installer_sdc2/src/start_check.h): on a
// clock with an unknown flash layout none of the writing steps may run, and
// the factory firmware comes back after three failed runs in a row.
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_start.cpp
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../installer_sdc2/src/start_check.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

using Parts = std::vector<LayoutPart>;
static const Parts kFactory(kFactoryParts, kFactoryParts + kLayoutParts);
static const Parts kInstalled(kInstalledParts, kInstalledParts + kLayoutParts);

// The layout found in a flash table with these parts.
static Layout layoutWith(const Parts& parts) {
  std::vector<uint8_t> table(0xC00, 0xFF);
  for (size_t i = 0; i < parts.size(); i++) {
    uint8_t* entry = &table[i * 32];
    std::memset(entry, 0, 32);
    entry[0] = 0xAA;
    entry[1] = 0x50;
    entry[2] = parts[i].type;
    entry[3] = parts[i].subtype;
    std::memcpy(entry + 4, &parts[i].address, 4);
    std::memcpy(entry + 8, &parts[i].size, 4);
  }
  return layoutOf(table.data(), table.size());
}

// Counts what the start would have written.
static int gNvsOpened, gFailures, gCleared, gSelected;
static bool gSelectWorks, gNvsWorks = true;
static const StartSteps kSpies = {
    [] { ++gNvsOpened; return gNvsWorks; },
    [] { return uint8_t(++gFailures); },
    [] { gFailures = 0; ++gCleared; },
    [] { ++gSelected; return gSelectWorks; },
};
static void reset(int failures, bool selectWorks = true) {
  gNvsOpened = gCleared = gSelected = 0;
  gFailures = failures;
  gSelectWorks = selectWorks;
}
static bool nothingWritten(int failures) {
  return !gNvsOpened && !gCleared && !gSelected && gFailures == failures;
}

static void layouts() {
  check("the factory layout", layoutWith(kFactory) == Layout::Factory);
  check("the layout of USP Mini", layoutWith(kInstalled) == Layout::Installed);
  check("an empty table is unknown", layoutWith({}) == Layout::Unknown);
  Parts odd = kInstalled;
  odd[3].address = 0x200000;
  check("a large app0 alone is not enough", layoutWith(odd) == Layout::Unknown);
  odd = kFactory;
  odd[1].address = 0xD000;
  check("another place of the boot choice is unknown", layoutWith(odd) == Layout::Unknown);
  odd = kFactory;
  odd.push_back({1, 0x03, 0xF000, 0x1000});
  check("one part more is unknown", layoutWith(odd) == Layout::Unknown);
  odd = kFactory;
  odd.pop_back();
  check("one part less is unknown", layoutWith(odd) == Layout::Unknown);
  odd = kFactory;
  odd[4] = odd[3];
  check("a part twice is unknown", layoutWith(odd) == Layout::Unknown);
}

static void unsuitableClock() {
  reset(0);
  check("an unknown layout is refused, an unusable NVS is not repaired",
        startCheck("UNKNOWN LAYOUT", Layout::Unknown, false, kSpies) == Start::Refuse && nothingWritten(0));
  reset(2);
  check("nor is a third crash counted or the boot choice changed",
        startCheck("UNKNOWN LAYOUT", Layout::Unknown, true, kSpies) == Start::Refuse && nothingWritten(2));
  check("a flash fault on a known layout writes nothing either",
        startCheck("FLASH TOO SMALL", Layout::Factory, true, kSpies) == Start::Refuse && nothingWritten(2));
  check("an unknown layout without a named fault is refused",
        startCheck(nullptr, Layout::Unknown, true, kSpies) == Start::Refuse && nothingWritten(2));
}

static void factoryClock() {
  reset(2);
  check("a normal start only opens the NVS",
        startCheck(nullptr, Layout::Factory, false, kSpies) == Start::Go && gNvsOpened == 1 &&
            gFailures == 2 && !gSelected);
  reset(1);
  check("the second crash: try again",
        startCheck(nullptr, Layout::Factory, true, kSpies) == Start::Go && gFailures == 2 && !gSelected);
  reset(2);
  check("the third crash: back to the factory firmware",
        startCheck(nullptr, Layout::Factory, true, kSpies) == Start::Factory && gSelected == 1 && gFailures == 0);
  reset(2, false);
  check("when the choice fails the count stays",
        startCheck(nullptr, Layout::Factory, true, kSpies) == Start::Go && gSelected == 1 && gFailures == 3 &&
            !gCleared);
  gSelectWorks = true;
  check("and the next failure tries it again", failureLeadsToFactory(Layout::Factory, kSpies) && gFailures == 0);
}

static void installedClock() {
  reset(5);
  check("no factory firmware is left on the layout of USP Mini",
        startCheck(nullptr, Layout::Installed, true, kSpies) == Start::Go && gFailures == 5 && !gSelected);
}

static void unusableNvs() {
  for (Layout layout : {Layout::Factory, Layout::Installed}) {
    reset(2);
    gNvsWorks = false;
    check("an NVS that cannot be used: refused, nothing counted or chosen",
          startCheck(nullptr, layout, true, kSpies) == Start::Refuse && gFailures == 2 && !gSelected && !gCleared);
    gNvsWorks = true;
  }
}

int main() {
  layouts();
  unsuitableClock();
  factoryClock();
  installedClock();
  unusableNvs();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
