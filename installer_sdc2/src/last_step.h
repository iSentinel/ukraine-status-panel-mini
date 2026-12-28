#pragma once
// The last step on a clock with the factory layout: the boot choice and the
// new partition table.
//
// No chip calls in here: tests/test_sdc2_installer_last_step.cpp runs it on
// a computer and checks which program starts after every failure.
#include "boot_choice.h"
#include "relay_table.h"
#include "table_write.h"

// Switch to the new layout with the downloaded firmware (already at
// 0x190000, its app1) started next. Returns nullptr, or why it did not work.
//
// The new table is made first: an unsuitable one changes nothing. Then the
// boot choice: under either table, slot 1 holds a program that starts (under
// the factory table the one in its app1), so a power cut between the two
// writes is safe.
//
// `repairing` is called again and again, with a pause in it, while the clock
// has no table at all: without one it would not start again, so it must not
// restart.
inline const char *switchLayout(const BootFlash &boot, const TableFlash &flash, relay_md5_fn md5,
                                void (*repairing)()) {
  static uint8_t old[RELAY_TABLE_BYTES], table[RELAY_TABLE_BYTES], check[RELAY_TABLE_BYTES];
  if (!flash.read(old, sizeof(old))) return "TABLE READ FAILED";
  if (const char *why = relay_build_table_md5(old, table, md5)) return why;
  if (!selectSlot(boot, 1)) return "BOOT CHOICE FAILED";
  // The one write that must not be interrupted (a few milliseconds).
  const TableResult result = replaceTable(flash, old, table, check, sizeof(table));
  if (result == TableResult::Replaced) return nullptr;
  if (result == TableResult::Lost) {
    do repairing();
    while (!putTable(flash, old, check, sizeof(old)));
  }
  return "TABLE WRITE FAILED";
}
