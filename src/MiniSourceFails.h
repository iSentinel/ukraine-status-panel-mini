#pragma once
// How often each data source failed since the panel started (audit A10),
// and how long the panel waits before it asks a failing source again (F22).
//
// /api/status shows the last error of a source only until its next good
// answer, so a source that fails now and then looks healthy when you happen
// to look. These counts stay until a restart. The alert source is not here:
// it has its own counts (miniAlertChecks and miniAlertGoodChecks) and its
// own pauses (MiniPollPolicy.h), which nothing here changes.
//
// A request that the panel did not send, for example for lack of memory, is
// no failure of the source: the server was never asked. Such requests have
// one count for all sources together, because static RAM is short.
//
// A request to a server that does not answer can stop the screen for up to
// 10 seconds, so a source that stays silent is asked less and less often:
// each pause is twice as long as the one before, up to a longest one. The
// pause grows only when some other request worked in between. When the
// Internet is gone every source fails, and none of them is to blame: the
// pauses then stay as they are, so the data is back soon after the Internet.
// Only plain C++ here, so the host test can check it
// (tests/test_source_fails.cpp).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH
#include "MiniPowerPoll.h"   // PowerRequest, powerRetryDelay()

namespace uspmini {

// To add a source: a name here and in kSourceNames, and a call of note() where
// its request ends.
enum class Source : uint8_t {
  Weather, Weather2, Air, Power, Targets, Map, Currency, Crypto, Fuel, Sports, Update, Shelly,
  SvitloBot, Backup
};
constexpr uint8_t kSourceCount = uint8_t(Source::Backup) + 1;
// Their names in /api/status and on the web page, kept in flash.
constexpr char kSourceNames[kSourceCount][10] USP_FLASH = {
    "weather", "weather2", "air", "power", "targets", "map", "currency",
    "crypto", "fuel", "sports", "update", "shelly", "svitlobot",
    "backup"};   // the backup source of the outage schedule

constexpr uint32_t kPauseMinuteMs = 60000UL;
// The longest pauses. The weather and the power schedule matter more than
// the rest, so theirs stay short. The largest value kept is 255 minutes.
constexpr uint32_t kLongestPauseMs = 60 * kPauseMinuteMs;
constexpr uint32_t kLongestWeatherPauseMs = 15 * kPauseMinuteMs;
constexpr uint32_t kLongestPowerPauseMs = 10 * kPauseMinuteMs;

class SourceFails {
 public:
  /**
   * Called when a request to `source` ended.
   *
   * @param ok    it brought a valid answer.
   * @param sent  false when the panel did not send it.
   */
  void note(Source source, bool ok, bool sent = true) {
    uint16_t& count = sent ? counts_[uint8_t(source)] : unsent_;
    if (!ok && count < UINT16_MAX) ++count;   // stops there, never starts again from 0
    // The Shelly is in the home network: its answer says nothing about the Internet.
    if (ok && source != Source::Shelly) internetWorks();
  }
  uint16_t of(Source source) const { return counts_[uint8_t(source)]; }
  /** Requests to all sources together that the panel did not send. */
  uint16_t unsent() const { return unsent_; }

  /** Called after a valid answer from the Internet, the alert checks included. */
  void internetWorks() { othersWork_ = UINT16_MAX; }

  /**
   * note() for a source whose pause grows. A request that was not sent
   * leaves the pause of the source as it is: it says nothing about the
   * server.
   *
   * @param ok      the request brought a valid answer.
   * @param status  its HTTP code; negative without an answer, 0: not sent.
   * @param usual   the usual pause after such an end of a request, ms.
   * @param longest the longest pause for this source, ms.
   * @return the pause before the next request, ms; never shorter than `usual`.
   */
  uint32_t pauseAfter(Source source, bool ok, int status, uint32_t usual,
                      uint32_t longest = kLongestPauseMs) {
    note(source, ok, status != 0);
    uint8_t& minutes = pauses_[uint8_t(source)];
    if (ok) minutes = 0;
    uint32_t pause = minutes * kPauseMinuteMs;
    if (ok || !status) return pause > usual ? pause : usual;
    const uint16_t bit = uint16_t(1u << uint8_t(source));
    if (othersWork_ & bit) pause *= 2;
    othersWork_ &= uint16_t(~bit);   // until the next good answer of any source
    if (pause > longest) pause = longest;
    if (pause < usual) pause = usual;
    minutes = uint8_t(pause / kPauseMinuteMs);
    return pause;
  }

  /** The pause of a source that does not answer now, in minutes; 0 after a
   *  good answer and for the sources without a growing pause. */
  uint8_t pauseMinutes(Source source) const { return pauses_[uint8_t(source)]; }

  /** The source was switched on or off, or its settings changed: what
   *  happened before no longer counts. */
  void forgetPause(Source source) { pauses_[uint8_t(source)] = 0; }

 private:
  static_assert(kSourceCount <= 16, "othersWork_ has one bit for each source");
  uint16_t counts_[kSourceCount] = {};
  uint16_t unsent_ = 0;   // see unsent()
  // For each source: another request worked since this source last failed.
  uint16_t othersWork_ = 0;
  uint8_t pauses_[kSourceCount] = {};   // see pauseMinutes()
};

/**
 * The end of a request for the power schedule: counts it and gives the pause
 * after a failure (PowerPoll::finish()). Only a whole update ends a longer
 * pause: a good summary with a bad group after it, again and again, is a
 * source that fails.
 */
inline uint32_t powerFailPause(SourceFails& fails, PowerRequest request, bool ok, int status) {
  if (ok && request == PowerRequest::Summary) {
    fails.note(Source::Power, true);
    return 0;   // the group follows at once
  }
  return fails.pauseAfter(Source::Power, ok, status, powerRetryDelay(status), kLongestPowerPauseMs);
}

}  // namespace uspmini
