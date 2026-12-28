// The SDC2 installer replaces the clock's partition table once. A clock
// without a table does not start, so this test runs that step
// (installer_sdc2/src/table_write.h) on a flash that fails on purpose and
// checks what is left in it.
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_table_write.cpp
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../installer_sdc2/src/table_write.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static const size_t kSize = 0xC00;
static uint8_t gFlash[kSize];  // what the pretend flash holds
static uint8_t gOld[kSize], gWanted[kSize], gScratch[kSize];

static int gWrites = 0;       // writes so far
static int gBadErases = 0;    // this many erases report an error first
static int gBadWrites = 0;    // this many writes report an error first
static int gWrongWrites = 0;  // this many writes "work" but store a wrong byte
static int gBadReads = 0;     // this many reads report an error first

static bool takeOne(int& left) {
  if (left == 0) return false;
  --left;
  return true;
}

static bool eraseFlash() {
  if (takeOne(gBadErases)) return false;
  std::memset(gFlash, 0xFF, kSize);
  return true;
}

// Flash can only turn 1 bits into 0: writing without an erase spoils it.
static bool writeFlash(const uint8_t* table, size_t size) {
  ++gWrites;
  if (takeOne(gBadWrites)) return false;
  for (size_t i = 0; i < size; ++i) gFlash[i] &= table[i];
  if (takeOne(gWrongWrites)) gFlash[100] ^= 0x01;
  return true;
}

static bool readFlash(uint8_t* table, size_t size) {
  if (takeOne(gBadReads)) return false;
  std::memcpy(table, gFlash, size);
  return true;
}

// Starts again: the flash holds the old table and nothing fails.
static void reset() {
  for (size_t i = 0; i < kSize; ++i) {
    gOld[i] = uint8_t(i);
    gWanted[i] = uint8_t(i * 7 + 3);
  }
  std::memcpy(gFlash, gOld, kSize);
  gWrites = gBadErases = gBadWrites = gWrongWrites = gBadReads = 0;
}

static TableResult run() {
  const TableFlash flash = {eraseFlash, writeFlash, readFlash};
  return replaceTable(flash, gOld, gWanted, gScratch, kSize);
}

static bool holds(const uint8_t* table) { return std::memcmp(gFlash, table, kSize) == 0; }

int main() {
  reset();
  check("a good flash gets the new table", run() == TableResult::Replaced && holds(gWanted));
  check("a good flash is written once", gWrites == 1);

  // One failure of each kind is repaired by the next attempt.
  for (int* fault : {&gBadErases, &gBadWrites, &gWrongWrites, &gBadReads}) {
    reset();
    *fault = kTableAttempts - 1;
    check("short trouble: the new table is still written", run() == TableResult::Replaced && holds(gWanted));
  }

  // The new table never works: the old one comes back.
  for (int* fault : {&gBadErases, &gBadWrites, &gWrongWrites, &gBadReads}) {
    reset();
    *fault = kTableAttempts;
    check("new table refused: the old one is back", run() == TableResult::Restored && holds(gOld));
  }

  // Nothing can be written: this is reported, after a limited number of tries.
  reset();
  gBadWrites = 1000;
  check("a dead flash is reported", run() == TableResult::Lost);
  check("the number of tries is limited", gWrites == 2 * kTableAttempts);

  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
