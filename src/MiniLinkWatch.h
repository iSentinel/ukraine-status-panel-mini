#pragma once
// Watches for a connection that works only partly (issues 431 and 436).
//
// Wi-Fi can say "connected" while longer messages to the panel are lost.
// Such a bad time takes 5 to 10 minutes, and most alert checks in it still
// succeed. This record counts bad times, so that /api/status can tell how
// often they come and whether the home network was affected too.
//
// The SmallTV Ultra joins the network again in a bad time (takeJoin()): in
// the measured ones the loss ended with a new join, but could come back.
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
 * What an HTTPS request that was sent says about the connection.
 *
 * @param status  its HTTP code, negative without an answer.
 * @param tls     its TLS error, 0 for none. The server did answer then.
 * @param expired its time ran out, also in the middle of the answer.
 */
constexpr LinkAnswer linkAnswer(int status, int tls, bool expired) {
  return expired || (status < 0 && !tls) ? LinkAnswer::Failed
         : status > 0                    ? LinkAnswer::Good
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

  /** True when the panel should join the network again now: the last alert
   *  check had no answer and is at least the second one in this bad time.
   *  Another join in it needs two more of them, kQuietMs since the last join
   *  and an answered check in between: a server that is down costs one join. */
  bool takeJoin(uint32_t now) {
    if (state_ == LinkState::Healthy || bad_.ms || misses_ < kChecks) return false;
    if (joined_ && (!answeredSince_ || now - joinAt_ < kQuietMs)) return false;
    joined_ = true;
    answeredSince_ = false;
    joinAt_ = now;
    misses_ = 0;
    if (joins_ < UINT16_MAX) ++joins_;
    return true;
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

 private:
  static constexpr uint8_t kChecks = 2;   // unanswered checks before Degraded or a join
  // A bad time is over when no check went unanswered for so long. In the
  // measured ones up to 4 minutes passed between two of them.
  static constexpr uint32_t kQuietMs = 300000;

  static void countUp(uint8_t& count) {
    if (count < UINT8_MAX) ++count;
  }

  void noteAlert(bool answered, uint32_t now) {
    if (!answered) {
      if (state_ == LinkState::Healthy) startBadTime(now);
      countUp(bad_.checks);
      countUp(misses_);
      bad_.ms = 0;
      lastMiss_ = now;
      return;
    }
    answeredSince_ = true;
    if (state_ != LinkState::Healthy && !bad_.ms) {
      bad_.ms = now - bad_.at;
      if (bad_.ms > longest_) longest_ = bad_.ms;
    }
  }

  void startBadTime(uint32_t now) {
    state_ = LinkState::Suspect;
    bad_ = BadTime{};
    bad_.at = now;
    joined_ = false;
    misses_ = 0;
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
  uint32_t joinAt_ = 0;       // millis() of the last join
  uint16_t times_ = 0;
  uint16_t degraded_ = 0;
  uint16_t joins_ = 0;
  LinkState state_ = LinkState::Healthy;
  uint8_t misses_ = 0;        // unanswered checks since the last join or the start
  bool joined_ = false;       // this bad time had a join
  bool answeredSince_ = false;   // a check was answered after that join
  bool homeWorked_ = false;   // the Shelly answered the last time
};

}  // namespace uspmini
