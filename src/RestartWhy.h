#pragma once
// Why the panel started, in words its owner understands.
//
// The chip only knows a few reasons, and "software restart" hides most of
// what happens: a firmware update, a button on the web page, the end of the
// setup mode. So the panel writes down its own reason right before a planned
// restart. The note is one 32-bit number in memory that survives a restart
// but not a power cut (Platform.cpp, Platform_esp32.cpp), and the next start
// reads and deletes it.
// Only plain C++ here, so the host test can check it
// (tests/test_restart_why.cpp).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

// To add a reason: a name at the end here and in kRestartNames, and a text for
// the owner at the end of RESTART_TEXTS (webui.html). The numbers are in the
// files of the event history (MiniEventLog.h): never change them.
enum class RestartWhy : uint8_t {
  Restart,      // a restart nobody explained, for example of an older firmware
  Power,        // the power was switched on
  LowPower,     // the supply voltage dropped (only the ESP32 tells it)
  Crash,        // an error in the program, or no memory left
  Frozen,       // a watchdog restarted a panel that no longer answered
  // Planned restarts. Only these are written down, and a fault that the
  // setup mode passes on (restartAfterSetup()).
  Button,       // "Reboot" on the web page
  Settings,     // new settings that need a restart
  Backup,       // settings restored from a file
  Update,       // new firmware
  Factory,      // factory reset
  Wifi,         // setup mode ended: the saved network is back
  RescueEnd,    // rescue mode ended (main.cpp)
  AfterCrash,   // the pause after a crash ended (CrashRestart.h)
  WifiStuck     // a dead connection did not come back (KeepAliveGuard.h)
};
constexpr uint8_t kRestartWhyCount = uint8_t(RestartWhy::WifiStuck) + 1;
// Their names in /api/status, kept in flash.
constexpr char kRestartNames[kRestartWhyCount][12] USP_FLASH = {
    "restart", "power", "low-power", "crash", "frozen", "button", "settings",
    "backup", "update", "factory", "wifi", "rescue-end", "after-crash",
    "wifi-stuck"};

inline const char* restartName(RestartWhy why) { return kRestartNames[uint8_t(why)]; }

/** The note of a planned restart: a mark, the reason and its opposite, so
 *  that random memory after a power cut is not taken for a note. */
constexpr uint32_t restartNote(RestartWhy why) {
  return 0x52570000u | uint32_t(uint8_t(~uint8_t(why))) << 8 | uint8_t(why);
}

/**
 * What to write down when the setup mode ends with a restart of its own.
 *
 * A fault can be followed by a slow join, the setup mode and this second
 * restart. The owner must still see the fault, so it is passed on. It stays
 * while one setup mode follows another, and any other restart ends it.
 *
 * @param start why the panel started before the setup mode.
 */
inline RestartWhy restartAfterSetup(RestartWhy start) {
  const bool fault = start == RestartWhy::Crash || start == RestartWhy::Frozen ||
                     start == RestartWhy::AfterCrash;
  return fault ? start : RestartWhy::Wifi;
}

/** The reason in a note; Restart when `note` is not one. What only the chip
 *  can know (the power, a low voltage) is never taken from a note. */
inline RestartWhy restartFromNote(uint32_t note) {
  const uint8_t why = uint8_t(note);
  const bool noted = why >= uint8_t(RestartWhy::Crash) && why < kRestartWhyCount;
  return noted && note == restartNote(RestartWhy(why)) ? RestartWhy(why) : RestartWhy::Restart;
}

/**
 * Why the panel started.
 *
 * @param chip    what the chip says; Restart for a software restart.
 * @param crashed the last run left a crash record. After some errors (no
 *                memory left) the ESP8266 reports a plain software restart.
 * @param note    the note found in memory.
 */
inline RestartWhy restartWhy(RestartWhy chip, bool crashed, uint32_t note) {
  if (chip != RestartWhy::Restart) return chip;
  return crashed ? RestartWhy::Crash : restartFromNote(note);
}
