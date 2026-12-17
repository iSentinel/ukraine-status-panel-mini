#pragma once
// The diagnostics screen (ROADMAP 0.6.2, F05).
//
// One screen of the rotation that tells how the panel itself is doing:
// the firmware version, how long it has been running, the Wi-Fi signal,
// free memory (now and the lowest since the start), and how long ago the
// alerts, the weather and the Shelly meter last answered. It is off by
// default; the owner switches it on in the screen list of the web page.
//
// The screen only shows what the panel already knows: it makes no network
// requests of its own and shows no passwords, keys or addresses.
//
// This file holds only the text rules (no drawing), so they can be tried
// on a computer: tests/test_diag_screen.cpp. The drawing is in
// MiniMode.cpp (drawDiagFrame(), drawDiagValues()).
#include <stddef.h>
#include <stdint.h>
#include "MiniFlashText.h"   // USP_SNPRINTF()
#include "MiniSvitlobot.h"   // formatShortAge()

// 0 builds the screen out: it is never in the rotation and the web page
// hides its line in the screen list.
#ifndef USP_MINI_DIAG_SCREEN
#define USP_MINI_DIAG_SCREEN 1
#endif

namespace uspmini {

/** Colour of one value of the screen. */
enum class DiagTone : uint8_t {
  Good,   // all is well: the usual text colour
  Warn,   // something needs a look: yellow
  Off     // switched off or not known yet: grey
};

/** A Wi-Fi signal weaker than this (in dBm) is shown in yellow. */
constexpr int kDiagWeakRssi = -80;

/** Rows of the screen, top to bottom. */
enum class DiagRow : uint8_t { Version, Uptime, Wifi, Memory, Alerts, Weather, Shelly };
constexpr uint8_t kDiagRows = 7;

/**
 * How long the panel has been running: "3 д 04:12" (days, hours and
 * minutes) or "04:12" below one day.
 *
 * @param sec     seconds since the start
 * @param dayWord the short word for days in the screen language
 */
inline void formatUptime(char* out, size_t size, uint32_t sec, const char* dayWord) {
  const unsigned days = unsigned(sec / 86400u);
  const unsigned hours = unsigned(sec / 3600u % 24u);
  const unsigned minutes = unsigned(sec / 60u % 60u);
  if (days)
    USP_SNPRINTF(out, size, "%u %s %02u:%02u", days, dayWord, hours, minutes);
  else
    USP_SNPRINTF(out, size, "%02u:%02u", hours, minutes);
}

/**
 * The Wi-Fi signal: "-67 dBm". Without a connection to a home network
 * (also while the panel runs its own access point) the value is "--".
 *
 * @return Warn for a weak signal or no connection, Good otherwise.
 */
inline DiagTone formatWifi(char* out, size_t size, bool connected, int rssi) {
  if (!connected) {
    USP_SNPRINTF(out, size, "%s", "--");
    return DiagTone::Warn;
  }
  USP_SNPRINTF(out, size, "%d dBm", rssi);
  return rssi < kDiagWeakRssi ? DiagTone::Warn : DiagTone::Good;
}

/**
 * Free memory in whole kilobytes: "31 / 18 KB" is 31 KB free now and
 * 18 KB at the lowest since the start. "31 KB" while the lowest is not
 * measured yet (`lowest` is UINT32_MAX).
 */
inline void formatMemory(char* out, size_t size, uint32_t free, uint32_t lowest) {
  if (lowest == UINT32_MAX)
    USP_SNPRINTF(out, size, "%u KB", unsigned(free / 1024u));
  else
    USP_SNPRINTF(out, size, "%u / %u KB", unsigned(free / 1024u), unsigned(lowest / 1024u));
}

/** What the panel knows about one source of data (alerts, weather, Shelly). */
struct DiagSource {
  bool on = false;       // the source is in use (set up and switched on)
  bool known = false;    // a good answer came since the start
  uint32_t ageSec = 0;   // seconds since the last good answer (when known)
  bool fresh = false;    // the last good answer is still new enough to use
  bool failing = false;  // the last request failed
};

/** Words for formatSource() in the screen language. */
struct DiagWords {
  const char* units[4];   // seconds, minutes, hours, days (formatShortAge())
  const char* off;        // the source is not in use: "вимк."
  const char* none;       // no good answer yet: "немає"
};

/**
 * How long ago a source last answered well: "12 с", "5 хв", "3 дн";
 * the "off" word when it is not in use, the "none" word before its first
 * good answer.
 *
 * @return Off when not in use or still waiting for the first answer;
 *         Warn when the last request failed or the last good answer is
 *         too old to use (each source has its own limit, `fresh`), so old
 *         data never looks healthy; Good otherwise.
 */
inline DiagTone formatSource(char* out, size_t size, const DiagSource& s, const DiagWords& w) {
  if (!s.on) {
    USP_SNPRINTF(out, size, "%s", w.off);
    return DiagTone::Off;
  }
  if (s.known)
    formatShortAge(out, size, s.ageSec, w.units);
  else
    USP_SNPRINTF(out, size, "%s", w.none);
  if (s.failing || (s.known && !s.fresh)) return DiagTone::Warn;
  return s.known ? DiagTone::Good : DiagTone::Off;
}

/**
 * Time since the start in seconds, also after millis() starts again from
 * zero (it does so every 2^32 ms, about 49.7 days). Call tick() at least
 * once in every 49 days (the panel calls it on every screen update: a
 * cheap comparison); seconds() does the division, only when the value is
 * shown.
 */
class Uptime {
 public:
  /** Notice a turn of millis(); `nowMs` is millis(). */
  void tick(uint32_t nowMs) {
    if (nowMs < lastMs_) ++turns_;   // millis() went round once more
    lastMs_ = nowMs;
  }
  /** Seconds since the start; `nowMs` is millis(). */
  uint32_t seconds(uint32_t nowMs) {
    tick(nowMs);
    return uint32_t(((uint64_t(turns_) << 32) | nowMs) / 1000u);
  }

 private:
  uint32_t lastMs_ = 0;
  uint32_t turns_ = 0;   // how many times millis() went round
};

}  // namespace uspmini
