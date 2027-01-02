// The Wi-Fi password that the installer left in the chip is removed for
// certain (MiniClearOnce.h): a removal that fails is tried again at every
// start, and a reset to factory settings makes the next start look again.
//
// Build: g++ -std=c++17 -I src tests/test_clear_once.cpp
#include <cstdio>

#include "MiniClearOnce.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The chip as src/ChipWifi.h sees it. It outlives a restart of the program.
struct FakeChip {
  bool network = true;    // a network is saved
  bool erases = true;     // false: the flash refuses
  bool keepsMark = true;  // false: the mark cannot be written
  bool mark = false;
  int looks = 0;          // how often the Wi-Fi had to be switched on
  bool marked() { return mark; }
  void setMark() { mark = keepsMark; }
  bool clear() {
    ++looks;
    if (network && !erases) return false;
    network = false;
    return true;
  }
};

int main() {
  FakeChip chip;
  chip.erases = false;
  uspmini::clearOnce(chip);
  check("a removal that fails leaves no mark", chip.network && !chip.mark);
  uspmini::clearOnce(chip);
  check("the next start, with settings already saved, tries again", chip.network && chip.looks == 2);

  chip.mark = false;   // what a reset to factory settings does
  chip.erases = true;
  uspmini::clearOnce(chip);
  check("after a reset the network is removed", !chip.network && chip.mark);
  uspmini::clearOnce(chip);
  check("later starts do not look any more", chip.looks == 3);

  chip.network = true;
  chip.mark = false;
  uspmini::clearOnce(chip);
  check("a reset clears a network that came later", !chip.network && chip.looks == 4);

  FakeChip noMark;
  noMark.keepsMark = false;
  uspmini::clearOnce(noMark);
  uspmini::clearOnce(noMark);
  check("without a mark every start looks", !noMark.network && noMark.looks == 2);
  return failed ? 1 : 0;
}
