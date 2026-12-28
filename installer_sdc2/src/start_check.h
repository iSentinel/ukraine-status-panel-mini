#pragma once
// What the installer may do at its start, before it writes anything.
//
// Every write of the installer relies on one of two known flash layouts. So
// the table is compared first, and on any other clock none of the writing
// steps below runs: no repair of the settings memory (NVS), no counting, no
// boot choice made by hand.
//
// No chip calls in here: the caller passes them in, so that
// tests/test_sdc2_installer_start.cpp can run it on a computer.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum class Layout {
  Unknown,
  Factory,    // partitions-factory.csv: two slots of 768 KB
  Installed,  // ../partitions/usp_sdc2_4mb_ota.csv: two slots of 1.5 MB
};

// One line of a layout: kind, address and size.
struct LayoutPart {
  uint8_t type, subtype;
  uint32_t address, size;
};
constexpr int kLayoutParts = 5;
constexpr LayoutPart kFactoryParts[kLayoutParts] = {
    {1, 0x02, 0x9000, 0x5000},     // nvs
    {1, 0x00, 0xE000, 0x2000},     // otadata: the boot choice
    {0, 0x10, 0x10000, 0xC0000},   // app0
    {0, 0x11, 0xD0000, 0xC0000},   // app1
    {1, 0x82, 0x190000, 0x270000}  // storage
};
constexpr LayoutPart kInstalledParts[kLayoutParts] = {
    {1, 0x02, 0x9000, 0x5000},
    {1, 0x00, 0xE000, 0x2000},
    {0, 0x10, 0x10000, 0x180000},
    {0, 0x11, 0x190000, 0x180000},
    {1, 0x82, 0x310000, 0xF0000}
};

// True when the table holds exactly these parts, each once and in any order.
inline bool layoutIs(const uint8_t *table, size_t size, const LayoutPart (&parts)[kLayoutParts]) {
  bool found[kLayoutParts] = {};
  int count = 0;
  for (size_t at = 0; at + 32 <= size && table[at] == 0xAA && table[at + 1] == 0x50; at += 32) {
    LayoutPart part = {table[at + 2], table[at + 3], 0, 0};
    memcpy(&part.address, table + at + 4, 4);
    memcpy(&part.size, table + at + 8, 4);
    int match = -1;
    for (int i = 0; i < kLayoutParts; ++i)
      if (!found[i] && parts[i].type == part.type && parts[i].subtype == part.subtype &&
          parts[i].address == part.address && parts[i].size == part.size)
        match = i;
    if (match < 0) return false;
    found[match] = true;
    ++count;
  }
  return count == kLayoutParts;
}

inline Layout layoutOf(const uint8_t *table, size_t size) {
  if (layoutIs(table, size, kFactoryParts)) return Layout::Factory;
  if (layoutIs(table, size, kInstalledParts)) return Layout::Installed;
  return Layout::Unknown;
}

// Failed runs in a row after which the factory firmware is started again.
constexpr uint8_t kRunsBeforeFactory = 3;

// The writing steps of the start.
struct StartSteps {
  bool (*openNvs)();          // false: it cannot be used
  uint8_t (*countFailure)();  // one more failed run; gives their number
  void (*clearFailures)();
  bool (*selectFactory)();    // the next start uses the factory firmware
};

enum class Start {
  Go,       // install
  Factory,  // restart: the factory firmware was chosen
  Refuse,   // an unsuitable clock; no boot choice was made
};

// Count a failed run. True when the factory firmware was chosen for the next
// start. The count is cleared only after that worked, so that otherwise the
// next failure tries it again.
inline bool failureLeadsToFactory(Layout layout, const StartSteps &steps) {
  if (layout != Layout::Factory) return false;   // there is no factory firmware any more
  if (steps.countFailure() < kRunsBeforeFactory || !steps.selectFactory()) return false;
  steps.clearFailures();
  return true;
}

// `fault`: why the flash is unsuitable, or nullptr. `crashed`: the last run
// ended in a crash, which counts as a failed run.
inline Start startCheck(const char *fault, Layout layout, bool crashed, const StartSteps &steps) {
  if (fault || layout == Layout::Unknown) return Start::Refuse;
  // Without the NVS there is no Wi-Fi and no count of failed runs. A repair
  // would erase the Wi-Fi of the factory firmware.
  if (!steps.openNvs()) return Start::Refuse;
  return crashed && failureLeadsToFactory(layout, steps) ? Start::Factory : Start::Go;
}
