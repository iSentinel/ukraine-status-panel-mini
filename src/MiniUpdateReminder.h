#pragma once
// A reminder on the whole screen that a newer firmware is available.
//
// The update check (MiniUpdateCheck.h) finds a newer version of the
// panel's own build and marks it on the clock screen with a small arrow.
// That mark is easy to miss, so the panel also shows a short message on
// the whole screen, such as "Нова версія 0.6.2. Оновіть за адресою
// 192.168.1.50" (the address of the panel's web page): right after the newer version is found, then every
// 4 hours, for 8 seconds each time. Nothing is downloaded or installed:
// the owner updates the panel from its web page.
//
// Alerts always come first. The reminder waits while an alert is on (or
// its state is unknown), while the "all clear" note is shown and while
// another message covers the screen, and an alert that starts removes the
// reminder at once (MiniMode::drawNotice()).
#include <stddef.h>
#include <stdint.h>
#include "MiniCities.h"      // Language
#include "MiniFlashText.h"   // USP_SNPRINTF()

namespace uspmini {
constexpr uint32_t kUpdateReminderMs = 14400000;   // shown again every 4 hours
constexpr uint8_t kUpdateReminderSec = 8;          // each time for 8 seconds

/**
 * Write the reminder text in the screen language into `out`, for example
 * "New version 0.6.2. Update it at 192.168.1.50".
 *
 * Each text, with the longest version (20 characters) and the longest
 * address, fits in 96 bytes: the size of a screen message
 * (MiniMode::kNoticeSize); tests/test_update_reminder.cpp checks it.
 *
 * @param lang    screen language.
 * @param version the newer version, such as "0.6.2".
 * @param ip      the panel's address (IPv4, first number in the top byte).
 * @param out     the text; cut short when `size` is too small.
 * @param size    room in `out`, with the end mark.
 * @return the length of the full text (as snprintf() returns it).
 */
inline int updateReminderText(Language lang, const char* version, uint32_t ip,
                              char* out, size_t size) {
  // The four numbers of the address, first to last.
  const unsigned a = ip >> 24, b = (ip >> 16) & 255, c = (ip >> 8) & 255, d = ip & 255;
  // Each text is written out in the call: USP_SNPRINTF() keeps it in flash.
  if (lang == Language::Uk)
    return USP_SNPRINTF(out, size, "Нова версія %s. Оновіть за адресою %u.%u.%u.%u",
                        version, a, b, c, d);
  if (lang == Language::Ru)
    return USP_SNPRINTF(out, size, "Новая версия %s. Обновите по адресу %u.%u.%u.%u",
                        version, a, b, c, d);
  return USP_SNPRINTF(out, size, "New version %s. Update it at %u.%u.%u.%u",
                      version, a, b, c, d);
}

/**
 * Decides when the update reminder is shown: right after a newer version
 * becomes known, then every kUpdateReminderMs. While the panel is not
 * quiet (an alert, another message), the reminder waits and is shown as
 * soon as the panel is quiet again.
 */
class UpdateReminder {
 public:
  /**
   * Call on every screen update.
   *
   * @param now       millis().
   * @param available true while a newer version is known.
   * @param quiet     true when nothing more important is on the screen.
   * @return true when the reminder should be shown now.
   */
  bool due(uint32_t now, bool available, bool quiet) {
    if (!available) {
      known_ = false;   // a version found later is shown at once again
      return false;
    }
    if (!known_) {      // a newer version has just become known
      known_ = true;
      shownAt_ = now;
      wait_ = 0;
    }
    if (!quiet || uint32_t(now - shownAt_) < wait_) return false;
    shownAt_ = now;
    wait_ = kUpdateReminderMs;
    return true;
  }

 private:
  uint32_t shownAt_ = 0;   // millis() of the last reminder
  uint32_t wait_ = 0;      // time to wait after it
  bool known_ = false;     // a newer version was known at the last call
};
}  // namespace uspmini
