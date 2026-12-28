#pragma once
// Which program slot the clock starts next. The choice is kept in two
// entries; the bootloader takes the valid one with the higher number.
//
// No chip calls in here: the caller passes them in, so that
// tests/test_sdc2_installer_last_step.cpp can run it on a computer with a
// flash that fails on purpose.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// One entry, as the bootloader reads it (esp_ota_select_entry_t).
struct BootEntry {
  uint32_t number;
  uint8_t label[20];
  uint32_t state;
  uint32_t crc;  // of `number`
};
constexpr uint32_t kBootNone = 0xFFFFFFFF;  // the number of an empty entry
constexpr uint32_t kBootValid = 2;          // the state ESP_OTA_IMG_VALID

// Access to the two entries (0 and 1). Each call returns true when it worked.
struct BootFlash {
  bool (*read)(int which, BootEntry &entry);
  bool (*erase)(int which);
  bool (*write)(int which, const BootEntry &entry);
  uint32_t (*crc)(uint32_t number);
};

// Choose program slot 0 or 1. The older entry is replaced, so that the
// present choice stays if anything fails. True only when the flash holds
// exactly the new entry.
inline bool selectSlot(const BootFlash &flash, uint32_t slot) {
  uint32_t newest = 0;
  int older = 0;
  for (int i = 0; i < 2; ++i) {
    BootEntry entry;
    if (!flash.read(i, entry)) return false;
    if (entry.number == kBootNone || entry.crc != flash.crc(entry.number)) continue;
    if (entry.number >= newest) {
      newest = entry.number;
      older = 1 - i;
    }
  }
  BootEntry wanted, found;
  memset(&wanted, 0xFF, sizeof(wanted));
  wanted.number = newest + 1;
  while ((wanted.number - 1) % 2 != slot) ++wanted.number;  // both layouts have two slots
  wanted.state = kBootValid;
  wanted.crc = flash.crc(wanted.number);
  return flash.erase(older) && flash.write(older, wanted) && flash.read(older, found) &&
         memcmp(&found, &wanted, sizeof(wanted)) == 0;
}

// Choose the other one of two program slots through `select`, which checks
// the program in it first. False, with nothing written, when there is no
// such slot.
template <typename Slot, typename Select>
bool selectOther(int slots, const Slot *other, Select select) {
  return slots == 2 && other && select(other);
}
