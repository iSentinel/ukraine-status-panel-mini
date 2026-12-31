// TxOrder.h - keeps the Wi-Fi library of the ESP8266 from mixing up two
// messages that it sends one after the other (issue 333, "mac 684").
//
// The library has several queues of messages to send. The radio reports the
// start and the end of each message. When the panel reads these reports late,
// the end of one message and the start of the next one, from another queue,
// can wait together. The library then takes the start first, forgets which
// queue it was sending, and books the end on the wrong one. Either it stops
// the panel on purpose (a restart by the watchdog, "mac 684"), or the first
// queue never sends again.
//
// This class puts the reports back in order: the start of another queue waits
// until the end of the running message is handled.
//
// When the panel is later still, two messages may be over. Their ends share
// one report, so one end is lost, and the next start finds a message that
// seems to be on the air for ever. That message is then handled as one that
// the router did not confirm: the library sends it again.
//
// In every other case the calls go to the library unchanged.
//
// No Arduino code in here: tests/test_tx_order.cpp runs it on a computer.
// TxOrderGuard.cpp connects it to the library.
#pragma once
#include <stdint.h>

namespace txorder {

constexpr uint32_t kEndWaits = 1u << 19;   // a report: a message ended
constexpr uint8_t kNoQueue = 0xff;
constexpr uint8_t kThisQueue = 10;         // "the queue that is sending now"

// `Library`: the functions of the Wi-Fi library and what it is doing.
//   active()       the queue that it is sending
//   frameOnAir()   true while the end of that message is not handled
//   waitsForAnswer(queue)   the queue asked the router and has no answer yet
//   answerStart(), dataStart()   handle the start of a message
//   notConfirmed()   handles the end of a message without a confirmation
//
// All functions run in the Wi-Fi interrupt, so the compiler has to put them
// inside their callers there (always_inline).
template <class Library>
class Order {
 public:
  // The panel asks the router for permission to send from `queue` (RTS).
  // `reports`: all reports that wait now.
  __attribute__((always_inline)) void answerStart(Library& library, uint32_t reports,
                                                  uint8_t queue) {
    if (mustWait(library, reports, queue)) {
      answerLater_ = queue;
      ++reordered_;
      return;
    }
    finishLost(library, reports, queue);
    asking_ = queue;
    library.answerStart(queue);
  }

  // The message itself starts.
  __attribute__((always_inline)) void dataStart(Library& library, uint32_t reports,
                                                uint8_t queue) {
    if (answerLater_ != kNoQueue) {   // after its RTS, which waits already
      dataLater_ = queue;
      return;
    }
    if (queue != kThisQueue && mustWait(library, reports, queue)) {
      dataLater_ = queue;
      ++reordered_;
      return;
    }
    if (queue != kThisQueue) finishLost(library, reports, queue);
    asking_ = kNoQueue;
    library.dataStart(queue);
  }

  // The queue whose end is reported. The radio names the queue of the last
  // start, which is the wrong one when that start had to wait.
  __attribute__((always_inline)) uint8_t endedQueue(Library& library, uint8_t named) const {
    return waits() ? library.active() : named;
  }

  // The end is handled: now the start that had to wait.
  __attribute__((always_inline)) void ended(Library& library) {
    asking_ = kNoQueue;
    if (answerLater_ != kNoQueue) {
      asking_ = answerLater_;
      answerLater_ = kNoQueue;
      library.answerStart(asking_);
    }
    if (dataLater_ != kNoQueue) {
      const uint8_t queue = dataLater_;
      dataLater_ = asking_ = kNoQueue;
      library.dataStart(queue);
    }
  }

  uint32_t reordered() const { return reordered_; }
  uint32_t lostEnds() const { return lostEnds_; }

 private:
  // A new message starts, no end waits, and the message of another queue is
  // still on the air: its end was lost.
  __attribute__((always_inline)) void finishLost(Library& library, uint32_t reports,
                                                 uint8_t queue) {
    if ((reports & kEndWaits) || !library.frameOnAir() || queue == library.active()) return;
    ++lostEnds_;
    library.notConfirmed();
  }
  __attribute__((always_inline)) bool waits() const {
    return answerLater_ != kNoQueue || dataLater_ != kNoQueue;
  }
  __attribute__((always_inline)) bool mustWait(Library& library, uint32_t reports,
                                               uint8_t queue) const {
    if (!(reports & kEndWaits)) return false;
    const uint8_t active = library.active();
    return queue != active && (library.frameOnAir() ||
                               (asking_ == active && library.waitsForAnswer(active)));
  }

  uint32_t reordered_ = 0;
  uint32_t lostEnds_ = 0;
  uint8_t asking_ = kNoQueue;        // the last one that asked the router
  uint8_t answerLater_ = kNoQueue;   // starts that wait for an end
  uint8_t dataLater_ = kNoQueue;
};

// How often each was needed since the start of the panel.
uint32_t reordered();
uint32_t lostEnds();

}  // namespace txorder
