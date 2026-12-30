#pragma once
// "What is new" after an update.
//
// The owner is told twice about a newer firmware that has just been
// installed:
//   - once on the screen: "Updated to 0.7.0. What is new: 192.168.1.50"
//     (MiniMode::tellNews()). An alert comes first; the message then waits;
//   - on the settings page: a card with the changes ("newsCard" in
//     webui.html), until its button "Got it" is pressed.
//
// The small file /news on the panel holds the version whose news the owner
// knows: "0.7.0", or "0.7.0+" while the message was shown but the card is
// still open. A panel updated from a firmware without this file has none, so
// it shows the news. A new panel gets the file at its first start
// (Settings.cpp): nothing was updated there.
//
// Only the three numbers of a version count: the next test build of the same
// version brings no news again, and neither does an older version.
//
// Plain C++ without the chip: tested on a computer (tests/test_news.cpp).
#include <stddef.h>
#include <stdint.h>
#include "MiniCities.h"        // Language
#include "MiniFlashText.h"     // USP_SNPRINTF()
#include "MiniUpdateCheck.h"   // versionNumbers(), compareVersions()

namespace uspmini {
#define USP_NEWS_FILE "/news"
constexpr uint8_t kNewsSec = 20;        // the message stays this long
constexpr size_t kNewsFileSize = 16;    // "999.999.999+" and the end mark

/** What the owner still has to see. */
enum class News : uint8_t {
  None,   // nothing
  Card,   // the card on the settings page
  All     // the message on the screen and the card
};

/**
 * What is left to show.
 *
 * @param stored  text of the file; "" when there is none. It is cut after
 *                the version.
 * @param running version of this firmware, three numbers (FW_VERSION).
 */
inline News newsLeft(char* stored, const char* running) {
  const size_t numbers = versionNumbers(stored);
  if (!numbers) return News::All;
  const bool cardOpen = stored[numbers] == '+';
  stored[numbers] = 0;
  const int newer = compareVersions(running, stored);
  if (newer > 0) return News::All;
  return newer == 0 && cardOpen ? News::Card : News::None;
}

/** Read from the file what is left to show. */
template <class FileSystem>
News readNews(FileSystem& fs, const char* running) {
  char text[kNewsFileSize] = {};
  auto file = fs.open(USP_NEWS_FILE, "r");
  if (file) {
    file.read(reinterpret_cast<uint8_t*>(text), sizeof(text) - 1);
    file.close();
  }
  return newsLeft(text, running);
}

/**
 * Write to the file what is left to show: News::Card or News::None.
 *
 * @return false when the file was not written; the news then comes again
 *         after a restart.
 */
template <class FileSystem>
bool saveNews(FileSystem& fs, const char* running, News left) {
  char text[kNewsFileSize];
  const int size = USP_SNPRINTF(text, sizeof(text), "%s%s", running,
                                left == News::Card ? "+" : "");
  auto file = fs.open(USP_NEWS_FILE, "w");
  if (!file) return false;
  const bool written = file.print(text) == size_t(size);
  file.close();
  return written;
}

/**
 * Write the message for the screen into `out`, in the screen language. With
 * the longest version and address it fits in a screen message
 * (MiniMode::kNoticeSize); tests/test_news.cpp checks it.
 *
 * @param ip the panel's address (IPv4, first number in the top byte).
 * @return the length of the full text (as snprintf() returns it).
 */
inline int newsText(Language lang, const char* version, uint32_t ip, char* out, size_t size) {
  const unsigned a = ip >> 24, b = (ip >> 16) & 255, c = (ip >> 8) & 255, d = ip & 255;
  if (lang == Language::Uk)
    return USP_SNPRINTF(out, size, "Оновлено до %s. Що нового: %u.%u.%u.%u", version, a, b, c, d);
  if (lang == Language::Ru)
    return USP_SNPRINTF(out, size, "Обновлено до %s. Что нового: %u.%u.%u.%u", version, a, b, c, d);
  return USP_SNPRINTF(out, size, "Updated to %s. What is new: %u.%u.%u.%u", version, a, b, c, d);
}
}  // namespace uspmini
