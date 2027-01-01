#pragma once
// Watches for a connection that works only partly (issues 431 and 436).
//
// Wi-Fi can say "connected" while longer messages to the panel are lost.
// Such a bad time takes 5 to 10 minutes, and most alert checks in it still
// succeed. This record counts bad times, so that /api/status can tell how
// often they come and whether the home network was affected too.
//
// The SmallTV Ultra joins the network again as a last resort (wantsJoin()).
// A bad time ends by itself: 20 measured ones with a new join were not shorter
// than 20 without, and a join that fails can keep the panel off the network
// for minutes. So it comes only after 10 minutes without any answer.
// Only the alert checks decide this, because they are what the panel is for.
// Two checks or more must stay without an answer, and every server of the
// alert place must be among those that did not answer (MiniAlertSource.h).
// So one server that is down costs no join where a second one stands in. In
// a district with only one server it costs one, about 2 seconds without Wi-Fi.
//
// Three ways are told apart: the alert server, every other server on the
// Internet, and the Shelly in the home network. A request counts as
// unanswered only when it was sent and its time ran out or the connection
// broke. One that the panel did not send (no memory) and one that a server
// answered with an error say nothing about the connection.
// Only plain C++ here, so the host test can check it
// (tests/test_link_watch.cpp).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {

enum class LinkWay : uint8_t { Alert, Internet, Home };

enum class LinkState : uint8_t {
  Healthy,    // no alert check went unanswered lately
  Suspect,    // one did
  Degraded,   // several did, and the home network failed as well
};
constexpr char kLinkStateNames[3][9] USP_FLASH = {"healthy", "suspect", "degraded"};

// What a request says about the connection.
enum class LinkAnswer : uint8_t {
  None,     // nothing: no request, or one that ended for another reason
  Good,     // something came back in time
  Failed,   // sent, and no whole answer in time
};

/**
 * What an HTTPS request says about the connection.
 *
 * @param status  its HTTP code, negative without an answer, 0: not sent.
 * @param tls     its TLS error, 0 for none. The server did answer then.
 * @param expired its time ran out, also in the middle of the answer.
 */
constexpr LinkAnswer linkAnswer(int status, int tls, bool expired) {
  return !status                           ? LinkAnswer::None
         : expired || (status < 0 && !tls) ? LinkAnswer::Failed
         : status > 0                      ? LinkAnswer::Good
                                           : LinkAnswer::None;
}

class LinkWatch {
 public:
  // One bad time: from the first unanswered alert check to the first
  // answered one after the last unanswered. The counts stop at 255.
  struct BadTime {
    uint32_t at = 0;        // millis() of the first unanswered check
    uint32_t ms = 0;        // how long it took; 0 while the last check has no answer
    uint8_t checks = 0;     // unanswered alert checks
    uint8_t internet = 0;   // unanswered requests to other servers
    uint8_t home = 0;       // unanswered requests to a Shelly that worked before
  };

  /** A request on `way` ended. */
  void note(LinkWay way, LinkAnswer answer, uint32_t now) {
    if (answer == LinkAnswer::None) return;
    state_ = state(now);   // an old bad time takes nothing more
    const bool answered = answer == LinkAnswer::Good;
    if (way == LinkWay::Alert) noteAlert(answered, now);
    else if (way == LinkWay::Home) noteHome(answered);
    else if (!answered && state_ != LinkState::Healthy) countUp(bad_.internet);
    if (state_ == LinkState::Suspect && bad_.checks >= kChecks && bad_.home) {
      state_ = LinkState::Degraded;
      if (degraded_ < UINT16_MAX) ++degraded_;
    }
  }

  /** The next alert checks ask this server (one bit, see serverBit()). */
  void asks(uint8_t server) { asked_ = server; }

  /** True when the panel should join the network again: no answer to the last
   *  two alert checks or more for 10 minutes, and none from any of `servers`
   *  (their bits).
   *  A check that was not sent counts neither way. After a join a check has
   *  to be answered first: a server that is down costs one join. netRejoin()
   *  in Net.h keeps the pause between two joins. */
  bool wantsJoin(uint32_t now, uint8_t servers) const {
    return state(now) != LinkState::Healthy && misses_ >= kChecks && answered_ &&
           now - silentAt_ >= kJoinAfterMs && (silent_ & servers) == servers;
  }

  /** The panel tried to join again, and the Wi-Fi library said yes or no. */
  void joined(bool accepted) {
    uint16_t& count = accepted ? joins_ : refused_;
    if (count < UINT16_MAX) ++count;
    answered_ = false;
    startCount();
  }

  /** The alert place changed or alerts were switched: the bad time ends. */
  void forget() { state_ = LinkState::Healthy; }

  // A bad time ends by itself, also when no request comes to say so.
  LinkState state(uint32_t now) const {
    return now - lastMiss_ >= kQuietMs ? LinkState::Healthy : state_;
  }
  uint16_t times() const { return times_; }         // bad times since the start
  uint16_t degraded() const { return degraded_; }   // those that became Degraded
  const BadTime& last() const { return bad_; }      // the last one or the one now
  uint32_t longestMs() const { return longest_; }
  uint16_t joins() const { return joins_; }         // new joins since the start
  uint16_t refusedJoins() const { return refused_; }   // those the library refused

 private:
  static constexpr uint8_t kChecks = 2;   // unanswered checks before Degraded or a join
  // A bad time is over when no check went unanswered for so long. In the
  // measured ones up to 4 minutes passed between two of them.
  static constexpr uint32_t kQuietMs = 300000;
  // No answer for so long before a join. The longest measured bad time took
  // 9 minutes, and some checks were answered in it.
  static constexpr uint32_t kJoinAfterMs = 600000;

  static void countUp(uint8_t& count) {
    if (count < UINT8_MAX) ++count;
  }

  // Count the unanswered checks from here.
  void startCount() { misses_ = silent_ = 0; }

  void noteAlert(bool answered, uint32_t now) {
    if (!answered) {
      if (state_ == LinkState::Healthy) startBadTime(now);
      countUp(bad_.checks);
      if (!misses_) silentAt_ = now;
      countUp(misses_);
      silent_ |= asked_;
      bad_.ms = 0;
      lastMiss_ = now;
      return;
    }
    answered_ = true;
    startCount();
    if (state_ != LinkState::Healthy && !bad_.ms) {
      bad_.ms = now - bad_.at;
      if (bad_.ms > longest_) longest_ = bad_.ms;
    }
  }

  void startBadTime(uint32_t now) {
    state_ = LinkState::Suspect;
    bad_ = BadTime{};
    bad_.at = now;
    startCount();
    if (times_ < UINT16_MAX) ++times_;
  }

  // A Shelly without power fails all the time and says nothing about the
  // connection: a failure counts only right after an answer.
  void noteHome(bool answered) {
    if (!answered && homeWorked_ && state_ != LinkState::Healthy) countUp(bad_.home);
    homeWorked_ = answered;
  }

  BadTime bad_;
  uint32_t longest_ = 0;
  uint32_t lastMiss_ = 0;     // millis() of the last unanswered check
  uint32_t silentAt_ = 0;     // millis() of the first of `misses_`
  uint16_t times_ = 0;
  uint16_t degraded_ = 0;
  uint16_t joins_ = 0;
  uint16_t refused_ = 0;
  LinkState state_ = LinkState::Healthy;
  uint8_t misses_ = 0;        // unanswered checks in a row since the last join
  uint8_t asked_ = 0;         // the server that the checks ask now
  uint8_t silent_ = 0;        // the servers of those unanswered checks
  bool answered_ = true;      // a check was answered since the last join
  bool homeWorked_ = false;   // the Shelly answered the last time
};

}  // namespace uspmini
