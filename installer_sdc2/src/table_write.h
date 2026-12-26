#pragma once
// Replaces the partition table of the clock. This is the only step of the
// installer that can leave the clock unable to start: without a table the
// chip finds no program. So every write is read back and repeated when it
// is wrong, and when the new table cannot be written the old one is put
// back.
//
// No chip calls in here: the caller passes them in, so that
// tests/test_sdc2_installer_table_write.cpp can run it on a computer with
// a flash that fails on purpose.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// How often one table is written before giving up.
constexpr int kTableAttempts = 3;

// Access to the flash area that holds the table. Each call returns true
// when it worked.
struct TableFlash {
  bool (*erase)();
  bool (*write)(const uint8_t *table, size_t size);
  bool (*read)(uint8_t *table, size_t size);
};

enum class TableResult {
  Replaced,  // the new table is in the flash
  Restored,  // it could not be written; the old one is back, nothing changed
  Lost,      // neither could be written: the clock must not restart now
};

// Writes one table and reads it back, up to kTableAttempts times.
// `scratch` is a buffer of `size` bytes for the reading. Returns true when
// the flash holds exactly this table.
inline bool putTable(const TableFlash &flash, const uint8_t *table, uint8_t *scratch, size_t size) {
  for (int attempt = 0; attempt < kTableAttempts; ++attempt) {
    if (flash.erase() && flash.write(table, size) && flash.read(scratch, size) &&
        memcmp(scratch, table, size) == 0)
      return true;
  }
  return false;
}

// Puts `wanted` in place of `old`, or puts `old` back.
inline TableResult replaceTable(const TableFlash &flash, const uint8_t *old, const uint8_t *wanted,
                                uint8_t *scratch, size_t size) {
  if (putTable(flash, wanted, scratch, size)) return TableResult::Replaced;
  if (putTable(flash, old, scratch, size)) return TableResult::Restored;
  return TableResult::Lost;
}
