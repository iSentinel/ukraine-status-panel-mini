#pragma once
#include <stdint.h>

#include <atomic>

namespace uspmini {

/**
 * One question for the address of a server, with a limited wait.
 *
 * The network library gives the answer later, from a task of its own. When
 * the panel no longer waits, the late answer is simply not used. start()
 * and finish() must both run while the network library is locked (inside
 * esp_netif_tcpip_exec() or in a callback of the library), so they never
 * run at the same time; wait() runs in the panel's main loop.
 *
 * @tparam Address  the library's type for an address.
 */
template <class Address>
class NameLookup {
 public:
  /** Begin a new question. Returns its number, needed by finish(). */
  uint32_t start() {
    state_ = State::Waiting;
    return ++number_;
  }

  /**
   * Note the answer. The answer to an older question is ignored.
   *
   * @param number  what start() returned for this question.
   * @param found   the address, or null when the name has none.
   */
  void finish(uint32_t number, const Address* found) {
    if (number != number_) return;
    if (found) address_ = *found;
    state_ = found ? State::Found : State::Missing;
  }

  /**
   * Wait for the answer.
   *
   * @param limit  longest wait in milliseconds.
   * @param now    returns the current millis().
   * @param pause  lets other tasks run for a moment.
   * @return true when address() holds the answer.
   */
  template <class Clock, class Pause>
  bool wait(uint32_t limit, Clock now, Pause pause) const {
    const uint32_t begun = now();
    while (state_ == State::Waiting && uint32_t(now() - begun) < limit) pause();
    return state_ == State::Found;
  }

  /** The address; only after wait() returned true. */
  const Address& address() const { return address_; }

 private:
  enum class State : uint8_t { Waiting, Found, Missing };
  Address address_{};
  uint32_t number_ = 0;
  std::atomic<State> state_{State::Missing};
};

}  // namespace uspmini
