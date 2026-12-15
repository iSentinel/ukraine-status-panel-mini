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
// its state is unknown), during a test alert, while the "all clear" note is
// shown and while another message covers the screen. The same checks are
// made while the reminder is on the screen: when one of them fails, or the
// version it names is no longer the newer one, the reminder goes away at
// once (MiniMode::drawNotice()). A message from /api/notify replaces it.
#include <stddef.h>
#include <stdint.h>
#include "MiniAlertState.h"  // Alert
#include "MiniCities.h"      // Language
#include "MiniFlashText.h"   // USP_SNPRINTF()

namespace uspmini {
constexpr uint32_t kUpdateReminderMs = 14400000;   // shown again every 4 hours
constexpr uint8_t kUpdateReminderSec = 8;          // each time for 8 seconds
constexpr uint32_t kUpdateReminderRetryMs = 60000; // no memory for it: try in 1 minute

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
 * True when nothing more important than the reminder wants the screen:
 * the alert state is known and clear, no test alert, no "all clear" note,
 * and the owner did not just ask for a screen (web page or touch). Checked
 * before the reminder is shown and on every screen update while it is.
 */
inline bool reminderQuiet(Alert alert, bool testAlert, bool allClear, bool asked) {
  return alert == Alert::Clear && !testAlert && !allClear && !asked;
}

/**
 * Decides when the update reminder is shown: right after a newer version
 * becomes known (or another newer version replaces it), then every
 * kUpdateReminderMs. While the panel is not quiet, the reminder waits and
 * is shown as soon as it is quiet again. When the screen message could not
 * be made (no free memory), it is tried again in kUpdateReminderRetryMs.
 *
 * The version is known by its revision (MiniClient::updateRevision()),
 * a number that grows each time the found version changes.
 */
class UpdateReminder {
 public:
  /**
   * Call on every screen update, before showing anything.
   *
   * @param now       millis().
   * @param available true while a newer version is known.
   * @param revision  the revision of that version.
   * @param quiet     reminderQuiet(), and no other screen message.
   * @return true when the reminder should be shown now. Then call shown()
   *         or failed().
   */
  bool due(uint32_t now, bool available, uint32_t revision, bool quiet) {
    if (!available) {
      known_ = false;   // a version found later is shown at once again
      return false;
    }
    if (!known_ || revision != revision_) {   // a new version is known
      known_ = true;
      revision_ = revision;
      at_ = now;
      wait_ = 0;
    }
    return quiet && uint32_t(now - at_) >= wait_;
  }

  /** The reminder is on the screen: the next one comes in 4 hours. */
  void shown(uint32_t now) { next(now, kUpdateReminderMs); }

  /** The reminder could not be shown (no memory): try again soon. */
  void failed(uint32_t now) { next(now, kUpdateReminderRetryMs); }

  /**
   * True while a shown reminder may stay on the screen: the panel is
   * still quiet and the version it names is still the newer one.
   */
  bool keep(bool quiet, bool available, uint32_t revision) const {
    return quiet && available && known_ && revision == revision_;
  }

 private:
  void next(uint32_t now, uint32_t wait) {
    at_ = now;
    wait_ = wait;
  }
  uint32_t revision_ = 0;  // revision of the version last seen
  uint32_t at_ = 0;        // millis() when the wait started
  uint32_t wait_ = 0;      // time to wait before the next reminder
  bool known_ = false;     // a newer version was known at the last call
};
}  // namespace uspmini
