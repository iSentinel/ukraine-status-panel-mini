// The last step of the SDC2 installer (installer_sdc2/src/last_step.h,
// boot_choice.h): the boot choice and the new partition table, on a pretend
// flash that fails on purpose. After every failure, and after a power cut
// between two writes, a program that starts must be chosen.
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_last_step.cpp
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../installer_sdc2/src/last_step.h"
#include "../installer_sdc2/src/start_check.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// ---- the pretend flash
static uint8_t gTable[RELAY_TABLE_BYTES];
static BootEntry gBoot[2];
static int gSteps;      // writing calls so far
static int gFailFrom;   // the writing calls from this one on fail ...
static int gFailCount;  // ... this many times
static int gRepairs;
static bool gReadFails;
static uint8_t gSpoil;  // offset + 1 of a byte that is written wrong, or 0

static bool stepFails() {
  const int step = gSteps++;
  return step >= gFailFrom && step - gFailFrom < gFailCount;
}
static uint32_t crcOf(uint32_t number) { return number * 2654435761u ^ 0x5A5A5A5Au; }
static const BootFlash kBoot = {
    [](int which, BootEntry& entry) {
      if (gReadFails) return false;
      entry = gBoot[which];
      return true;
    },
    [](int which) {
      if (stepFails()) return false;
      std::memset(&gBoot[which], 0xFF, sizeof(BootEntry));
      return true;
    },
    [](int which, const BootEntry& entry) {
      if (stepFails()) return false;
      gBoot[which] = entry;
      if (gSpoil) reinterpret_cast<uint8_t*>(&gBoot[which])[gSpoil - 1] ^= 1;
      return true;
    },
    crcOf,
};
static const TableFlash kTable = {
    [] {
      if (stepFails()) return false;
      std::memset(gTable, 0xFF, sizeof(gTable));
      return true;
    },
    [](const uint8_t* table, size_t size) {
      if (stepFails()) return false;
      std::memcpy(gTable, table, size);
      return true;
    },
    [](uint8_t* table, size_t size) {
      std::memcpy(table, gTable, size);
      return true;
    },
};
static void md5(const uint8_t*, size_t, uint8_t digest[16]) { std::memset(digest, 7, 16); }
static void repairing() { ++gRepairs; }

static void factoryTable() {
  std::memset(gTable, 0xFF, sizeof(gTable));
  for (int i = 0; i < kLayoutParts; i++) {
    uint8_t* entry = gTable + 32 * i;
    std::memset(entry, 0, 32);
    entry[0] = 0xAA;
    entry[1] = 0x50;
    entry[2] = kFactoryParts[i].type;
    entry[3] = kFactoryParts[i].subtype;
    std::memcpy(entry + 4, &kFactoryParts[i].address, 4);
    std::memcpy(entry + 8, &kFactoryParts[i].size, 4);
  }
}

static BootEntry entryOf(uint32_t number, uint32_t state = kBootValid) {
  BootEntry entry;
  std::memset(&entry, 0xFF, sizeof(entry));
  entry.number = number;
  entry.state = state;
  entry.crc = crcOf(number);
  return entry;
}

// The factory layout with the installer running in slot `slot`.
static void begin(uint32_t slot) {
  factoryTable();
  gBoot[0] = entryOf(slot + 3);
  gBoot[1] = entryOf(slot + 2);
  gSteps = gFailCount = gRepairs = 0;
  gReadFails = false;
  gSpoil = 0;
}

// The slot the bootloader takes, or -1 for none.
static int chosenSlot() {
  uint32_t newest = 0;
  for (const BootEntry& entry : gBoot)
    if (entry.number != kBootNone && entry.crc == crcOf(entry.number) && entry.state != 3 && entry.state != 4 &&
        entry.number > newest)
      newest = entry.number;
  return newest ? int((newest - 1) % 2) : -1;
}

// Which program starts now: both factory slots hold one, and of the new
// layout only slot 1 (the download).
static bool programStarts() {
  const Layout layout = layoutOf(gTable, sizeof(gTable));
  if (layout == Layout::Factory) return chosenSlot() >= 0;
  return layout == Layout::Installed && chosenSlot() == 1;
}

static const char* run() { return switchLayout(kBoot, kTable, md5, repairing); }

static void normalWay() {
  for (uint32_t slot : {0u, 1u}) {
    begin(slot);
    check(slot ? "from slot 1: the new firmware starts" : "from slot 0: the new firmware starts",
          !run() && layoutOf(gTable, sizeof(gTable)) == Layout::Installed && programStarts() && gSteps == 4);
  }
  begin(0);
  gBoot[0] = gBoot[1] = entryOf(kBootNone);
  check("from an empty boot choice as well", !run() && programStarts());
}

static void failures() {
  for (uint32_t slot : {0u, 1u})
    for (int from = 0; from < 4; from++)
      for (int count = 1; count <= 40; count++) {
        begin(slot);
        gFailFrom = from;
        gFailCount = count;
        const char* why = run();
        const bool moved = layoutOf(gTable, sizeof(gTable)) == Layout::Installed;
        if (!programStarts() || moved != !why) {
          std::printf("slot %u, from write %d, %d failures\n", unsigned(slot), from, count);
          check("a program starts after a failure", false);
        }
      }
  check("after every failed write a program starts", true);
  begin(0);
  gFailFrom = 2;
  gFailCount = 12;
  check("a lost table is repaired before anything else happens", run() && gRepairs && programStarts());
}

// No power from one write on: what does the clock start? Only the table
// itself (from the third write on) may leave it without a program.
static void powerCuts() {
  for (uint32_t slot : {0u, 1u})
    for (int cut : {0, 1, 2}) {
      begin(slot);
      gFailFrom = cut;
      gFailCount = 1000;
      selectSlot(kBoot, 1);
      check("a power cut around the boot choice is safe", programStarts());
    }
}

static void doubtfulChoice() {
  begin(0);
  gReadFails = true;
  check("an unreadable boot choice changes nothing", run() && gSteps == 0);
  for (uint8_t at : {0, 10, 24, 28}) {
    begin(0);
    gSpoil = uint8_t(at + 1);
    const char* why = run();
    check("a wrong byte in the boot choice keeps the table",
          why && !std::strcmp(why, "BOOT CHOICE FAILED") && layoutOf(gTable, sizeof(gTable)) == Layout::Factory &&
              programStarts());
  }
  begin(0);
  gTable[2 * 32 + 3] = 0x12;
  check("an unsuitable table changes nothing, not even the boot choice", run() && gSteps == 0);
}

// The bootloader passes over an entry marked invalid (3) or aborted (4),
// however high its number is. The only usable one must survive a failed write.
static void unusableEntries() {
  for (uint32_t state : {3u, 4u})
    for (int bad : {0, 1})
      for (uint32_t usableState : {kBootValid, 0xFFFFFFFFu})   // the second: never marked, the usual one
        for (int failFrom : {0, 1, 100}) {
          begin(0);
          gBoot[1 - bad] = entryOf(3, usableState);
          gBoot[bad] = entryOf(4, state);
          gFailFrom = failFrom;
          gFailCount = 1;
          const bool works = failFrom == 100;
          const char* why = run();
          check("an unusable entry is the one that is replaced",
                works ? !why && programStarts() : why && chosenSlot() == 0 && programStarts());
        }
}

static void highestNumber() {
  for (uint32_t number : {0xFFFFFFFDu, 0xFFFFFFFEu}) {
    begin(0);
    gBoot[0] = entryOf(number);
    check("no higher number left: nothing is erased", run() && gSteps == 0 && chosenSlot() == int((number - 1) % 2));
  }
  begin(0);
  gBoot[0] = entryOf(0xFFFFFFFCu);
  check("the last numbers still work", !run() && programStarts());
}

// The way back to the program that was there before (refuse(), three failures).
static void wayBack() {
  static int asked;
  asked = 0;
  const int slot = 5;
  const auto works = [](const int* other) { ++asked; return *other == 5; };
  const auto fails = [](const int*) { ++asked; return false; };
  check("no other slot: nothing is chosen", !selectOther(2, static_cast<const int*>(nullptr), works));
  check("one or three slots: nothing is chosen", !selectOther(1, &slot, works) && !selectOther(3, &slot, works));
  check("so nothing was written", asked == 0);
  check("a program that is not valid: no restart", !selectOther(2, &slot, fails) && asked == 1);
  check("a valid one is chosen", selectOther(2, &slot, works) && asked == 2);
}

int main() {
  normalWay();
  failures();
  powerCuts();
  doubtfulChoice();
  unusableEntries();
  highestNumber();
  wayBack();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
