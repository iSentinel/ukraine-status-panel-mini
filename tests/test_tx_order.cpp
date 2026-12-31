// Host test for src/TxOrder.h and src/TxOrderGuard.cpp (issue 333, "mac
// 684"): the start of the next message is reported together with the end of
// the running one. The calls go through the real wrappers of the guard.
// The functions of the closed Wi-Fi library are played by small stand-ins
// here, written after its machine code. This test says nothing about the
// real library: that takes a panel.
#define ARDUINO_ARCH_ESP8266
#define NONOSDK22x_190703
#define IRAM_ATTR
#include "../src/TxOrderGuard.cpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>

// The state of the library. lmacConfMib begins 4 bytes after it.
extern "C" uint32_t g_state[1 + 9 + 1 + 1 + 9 * 8];
uint32_t g_state[1 + 9 + 1 + 1 + 9 * 8];
asm(".globl lmacConfMib\n.set lmacConfMib, g_state + 4");

namespace {

constexpr uint8_t kNone = 8;   // the library: no queue is sending
constexpr uint32_t kEnd = txorder::kEndWaits;
constexpr uint32_t kSignal = 40;
constexpr uint32_t kReason = 1;
enum State : uint8_t { Idle = 0, Asked = 1, Sending = 2 };

std::string g_log;   // what the library handled, in order

uint8_t& activeQueue() { return reinterpret_cast<uint8_t*>(g_state)[0]; }
uint8_t& stateOf(uint32_t queue) {
  assert(queue < kNone);
  return reinterpret_cast<uint8_t*>(g_state)[48 + 36 * queue + 17];
}
uint32_t& frame() { return g_state[10]; }

void note(const char* what, uint32_t queue) { g_log += what + std::to_string(queue) + " "; }

// The message of the active queue is over. With `again` it goes back into
// its queue. "mac 684" and "mac 985": the library stops the panel when that
// queue is not sending.
void finish(const char* what, bool again) {
  const uint8_t queue = activeQueue();
  assert(frame() && stateOf(queue) == Sending);
  note(what, queue);
  stateOf(queue) = again ? Asked : Idle;
  frame() = 0;
  activeQueue() = kNone;
}

}  // namespace

extern "C" {

void __real_lmacProcessRtsStart(uint32_t queue) {
  activeQueue() = uint8_t(queue);
  note("rts", queue);
}

// The library stops the panel when the queue has nothing to send.
void __real_lmacProcessTXStartData(uint32_t queue) {
  if (queue == txorder::kThisQueue) queue = activeQueue();
  assert(stateOf(queue) == Asked);
  activeQueue() = uint8_t(queue);
  stateOf(queue) = Sending;
  frame() = 1;
  note("data", queue);
}

void __real_lmacProcessTxSuccess(uint32_t queue, uint32_t signal) {
  assert(queue == activeQueue() && signal == kSignal);
  finish("sent", false);
}

void __real_lmacProcessTxRtsError(uint32_t reason, uint32_t queue) {
  assert(reason == kReason && queue == activeQueue() && stateOf(queue) == Asked);
  note("rtsError", queue);
}

void __real_lmacProcessCtsTimeout(uint32_t queue) {
  assert(queue == activeQueue() && stateOf(queue) == Asked);
  note("noCts", queue);
}

void __real_lmacProcessTxError(uint32_t reason) {
  assert(reason == kReason);
  finish("error", true);
}

void __real_lmacProcessAckTimeout() { finish("noAck", true); }

}  // extern "C"

namespace {

// A fresh start: queues 2 and 5 each have a message for the radio.
void restart() {
  std::memset(g_state, 0, sizeof(g_state));
  activeQueue() = kNone;
  stateOf(2) = stateOf(5) = Asked;
  g_order = {};
  g_log.clear();
}

// The calls of the interrupt handler. `reports`: all reports that wait.
// `named`: the queue that the radio names, always the one of the last start.
void rts(uint8_t queue, uint32_t reports = 0) { usp_tx_answer_start(queue, reports); }
void data(uint8_t queue, uint32_t reports = 0) { usp_tx_data_start(queue, reports); }
void success(uint8_t named) { __wrap_lmacProcessTxSuccess(named, kSignal); }

void expect(const std::string& log, uint32_t reordered, uint32_t lostEnds = 0) {
  assert(g_log == log);
  assert(txorder::reordered() == reordered && txorder::lostEnds() == lostEnds);
}

// Every way in which a message that is on the air ends, with its name in
// the log. After a failure queue 2 still has its message.
struct End {
  const char* log;
  bool again;
  std::function<void(uint8_t)> report;
};
const End kEnds[] = {
    {"sent", false, success},
    {"error", true, [](uint8_t) { __wrap_lmacProcessTxError(kReason); }},
    {"noAck", true, [](uint8_t) { __wrap_lmacProcessAckTimeout(); }},
};
// The same for a question to the router that got no answer.
const End kNoAnswers[] = {
    {"noCts", true, [](uint8_t named) { __wrap_lmacProcessCtsTimeout(named); }},
    {"rtsError", true, [](uint8_t named) { __wrap_lmacProcessTxRtsError(kReason, named); }},
};

// Queue 2 sends its message once more after a failure.
std::string repeat(const End& end) {
  assert(stateOf(2) == (end.again ? Asked : Idle));
  if (!end.again) return "";
  data(2);
  success(2);
  return "data2 sent2 ";
}

// Every report is read in time: nothing changes.
void inTime() {
  for (const End& end : kEnds) {
    restart();
    rts(2);
    data(2);
    end.report(2);
    data(5);
    success(5);
    const std::string more = repeat(end);
    expect(std::string("rts2 data2 ") + end.log + "2 data5 sent5 " + more, 0);
  }
  for (const End& end : kNoAnswers) {
    restart();
    rts(2);
    end.report(2);
    const std::string more = repeat(end);
    expect(std::string("rts2 ") + end.log + "2 " + more, 0);
  }
}

// The end of queue 2 waits together with the start of queue 5: the message
// itself, the question to the router, or both. The radio names queue 5 for
// the end, and in the last case "the queue that is sending now" for the
// message.
void nextStartedAlready() {
  for (const End& end : kEnds) {
    const std::string first = std::string("data2 ") + end.log + "2 ";
    restart();
    data(2);
    data(5, kEnd);
    end.report(5);
    success(5);
    std::string more = repeat(end);
    expect(first + "data5 sent5 " + more, 1);

    restart();
    data(2);
    rts(5, kEnd);
    end.report(5);
    data(5);
    success(5);
    more = repeat(end);
    expect(first + "rts5 data5 sent5 " + more, 1);

    for (uint8_t named : {uint8_t(5), txorder::kThisQueue}) {
      restart();
      data(2);
      rts(5, kEnd);
      data(named, kEnd);
      end.report(5);
      success(5);
      more = repeat(end);
      expect(first + "rts5 data5 sent5 " + more, 1);
    }
  }
}

// The router did not answer queue 2, and queue 5 has started already. The
// radio names queue 5, but the end belongs to queue 2.
void noAnswerForTheFirst() {
  for (const End& end : kNoAnswers) {
    const std::string first = std::string("rts2 ") + end.log + "2 ";
    restart();
    rts(2);
    rts(5, kEnd);
    end.report(5);
    data(5);
    success(5);
    std::string more = repeat(end);
    expect(first + "rts5 data5 sent5 " + more, 1);

    restart();
    rts(2);
    data(5, kEnd);
    end.report(5);
    success(5);
    more = repeat(end);
    expect(first + "data5 sent5 " + more, 1);
  }
}

// The start and the end of one message read together: nothing changes.
void oneMessage() {
  restart();
  data(2, kEnd);
  success(2);
  rts(5, kEnd);
  __wrap_lmacProcessCtsTimeout(5);
  expect("data2 sent2 rts5 noCts5 ", 0);
}

// A start after the end, in the same run of the interrupt: the report of the
// end is still in the list, but it is handled.
void startAfterTheEnd() {
  restart();
  data(2);
  success(2);
  data(5, kEnd);
  success(5);
  expect("data2 sent2 data5 sent5 ", 0);
}

// Queue 2 asked, but its message was given up without an end. The next
// message is not held back.
void givenUp() {
  restart();
  rts(2);
  stateOf(2) = Idle;
  data(5, kEnd);
  success(5);
  expect("rts2 data5 sent5 ", 0);
}

// Two ends came as one: the end of queue 5 is lost. The next start, with or
// without the question to the router, has the message of queue 5 sent again.
void lostEnd() {
  for (bool asks : {false, true}) {
    restart();
    data(2);
    data(5, kEnd);
    success(5);
    stateOf(2) = Asked;   // queue 2 has a new message
    if (asks) rts(2);
    data(2);
    success(2);
    data(5);
    success(5);
    expect(asks ? "data2 sent2 data5 noAck5 rts2 data2 sent2 data5 sent5 "
                : "data2 sent2 data5 noAck5 data2 sent2 data5 sent5 ", 1, 1);
  }
}

}  // namespace

int main() {
  inTime();
  nextStartedAlready();
  noAnswerForTheFirst();
  oneMessage();
  startAfterTheEnd();
  givenUp();
  lostEnd();
  std::puts("Order of Wi-Fi messages: PASS");
}
