// Host test for src/TxOrder.h (issue 333, "mac 684"): the start of the next
// message is reported together with the end of the running one.
// The Wi-Fi library is played by a small stand-in, written after its machine
// code. This test says nothing about the real library: that takes a panel.
#include "../src/TxOrder.h"

#include <cassert>
#include <cstdio>
#include <string>

namespace {

constexpr uint8_t kNone = 8;   // the library: no queue is sending
constexpr uint32_t kEnd = txorder::kEndWaits;
enum State : uint8_t { Idle = 0, Asked = 1, Sending = 2 };

struct Library {
  uint8_t queue = kNone;
  bool onAir = false;
  State states[kNone] = {};
  std::string log;   // what was handled, in order

  uint8_t active() const { return queue; }
  bool frameOnAir() const { return onAir; }
  bool waitsForAnswer(uint8_t q) const { return q < kNone && states[q] == Asked; }

  void answerStart(uint8_t q) {
    queue = q;
    log += "rts" + std::to_string(q) + " ";
  }
  // The library stops the panel when the queue has nothing to send.
  void dataStart(uint8_t q) {
    if (q == txorder::kThisQueue) q = queue;
    assert(q < kNone && states[q] == Asked);
    queue = q;
    states[q] = Sending;
    onAir = true;
    log += "data" + std::to_string(q) + " ";
  }
  // "mac 684": the library stops the panel when the queue is not sending.
  void success() {
    assert(queue < kNone && states[queue] == Sending);
    log += "sent" + std::to_string(queue) + " ";
    states[queue] = Idle;
    queue = kNone;
    onAir = false;
  }
  // The message goes back into its queue and is sent again later.
  void notConfirmed() {
    assert(onAir && queue < kNone && states[queue] == Sending);
    log += "again" + std::to_string(queue) + " ";
    states[queue] = Asked;
    queue = kNone;
    onAir = false;
  }
  void noAnswer(uint8_t q) {   // the message stays and is sent again later
    log += "late" + std::to_string(q) + " ";
    queue = kNone;
  }
};

struct Panel {
  Library library;
  txorder::Order<Library> order;

  Panel() {   // queues 2 and 5 each have a message for the radio
    library.states[2] = library.states[5] = Asked;
  }
  // The end of a message, as the interrupt handler calls it. `named`: the
  // queue that the radio names.
  void success() {
    library.success();
    order.ended(library);
  }
  void noAnswer(uint8_t named) {
    library.noAnswer(order.endedQueue(library, named));
    order.ended(library);
  }
  void expect(const char* log, uint32_t reordered) {
    assert(library.log == log);
    assert(order.reordered() == reordered);
  }
};

// Every report is read in time: nothing changes.
void inTime() {
  Panel p;
  p.order.answerStart(p.library, 0, 2);
  p.order.dataStart(p.library, 0, 2);
  p.success();
  p.order.dataStart(p.library, 0, 5);
  p.success();
  p.expect("rts2 data2 sent2 data5 sent5 ", 0);
}

// The end of queue 2 waits together with the start of queue 5.
void nextStartedAlready() {
  Panel data;
  data.order.dataStart(data.library, 0, 2);
  data.order.dataStart(data.library, kEnd, 5);
  data.success();
  data.success();
  data.expect("data2 sent2 data5 sent5 ", 1);

  Panel rts;
  rts.order.dataStart(rts.library, 0, 2);
  rts.order.answerStart(rts.library, kEnd, 5);
  rts.success();
  rts.order.dataStart(rts.library, 0, 5);
  rts.success();
  rts.expect("data2 sent2 rts5 data5 sent5 ", 1);
}

// As above, and the message of queue 5 is on the air too. The radio names
// the queue or says "the queue that is sending now".
void nextStartedTwice() {
  for (uint8_t named : {uint8_t(5), txorder::kThisQueue}) {
    Panel p;
    p.order.dataStart(p.library, 0, 2);
    p.order.answerStart(p.library, kEnd, 5);
    p.order.dataStart(p.library, kEnd, named);
    p.success();
    p.success();
    p.expect("data2 sent2 rts5 data5 sent5 ", 1);
  }
}

// The router did not answer queue 2, and queue 5 asks already. The radio
// names queue 5, but the end belongs to queue 2.
void noAnswerForTheFirst() {
  Panel p;
  p.order.answerStart(p.library, 0, 2);
  p.order.answerStart(p.library, kEnd, 5);
  p.noAnswer(5);
  p.expect("rts2 late2 rts5 ", 1);
}

// The start and the end of one message read together: nothing changes.
void oneMessage() {
  Panel p;
  p.order.dataStart(p.library, kEnd, 2);
  p.success();
  p.order.answerStart(p.library, kEnd, 5);
  p.noAnswer(5);
  p.expect("data2 sent2 rts5 late5 ", 0);
}

// A start after the end, in the same run of the interrupt: the report of the
// end is still in the list, but it is handled.
void startAfterTheEnd() {
  Panel p;
  p.order.dataStart(p.library, 0, 2);
  p.success();
  p.order.dataStart(p.library, kEnd, 5);
  p.success();
  p.expect("data2 sent2 data5 sent5 ", 0);
}

// Queue 2 asked, but its message was given up without an end. The next
// message is not held back.
void givenUp() {
  Panel p;
  p.order.answerStart(p.library, 0, 2);
  p.library.states[2] = Idle;
  p.order.dataStart(p.library, kEnd, 5);
  p.success();
  p.expect("rts2 data5 sent5 ", 0);
}

// Two ends came as one: the end of queue 5 is lost. The next start, with or
// without the question to the router, has the message of queue 5 sent again.
void lostEnd() {
  for (bool rts : {false, true}) {
    Panel p;
    p.order.dataStart(p.library, 0, 2);
    p.order.dataStart(p.library, kEnd, 5);
    p.success();
    p.library.states[2] = Asked;   // queue 2 has a new message
    if (rts) p.order.answerStart(p.library, 0, 2);
    p.order.dataStart(p.library, 0, 2);
    p.success();
    p.order.dataStart(p.library, 0, 5);
    p.success();
    p.expect(rts ? "data2 sent2 data5 again5 rts2 data2 sent2 data5 sent5 "
                 : "data2 sent2 data5 again5 data2 sent2 data5 sent5 ", 1);
    assert(p.order.lostEnds() == 1);
  }
}

}  // namespace

int main() {
  inTime();
  nextStartedAlready();
  nextStartedTwice();
  noAnswerForTheFirst();
  oneMessage();
  startAfterTheEnd();
  givenUp();
  lostEnd();
  std::puts("Order of Wi-Fi messages: PASS");
}
