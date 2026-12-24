#pragma once
// How long the web page may keep the panel busy with one answer (audit A04).
//
// The panel does one thing at a time: while it sends an answer, no alert
// check can start. A browser on a bad connection that takes a few bytes now
// and then used to hold the panel for minutes, because the wait started
// again after every piece. Here the whole answer has one time limit.
// Needs nothing from Arduino, so tests/test_answer_limit.cpp runs it on the
// computer.
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace answer {

// The limit for one whole answer. An alert check may be late by at most
// 22 s (ALERT_LATE_LIMIT_MS in tools/panel_stress.py), so an answer must end
// before that. The ESP8266 core looks at the limit all the time. The ESP32
// core first waits up to 10 s for a client that takes nothing, and that wait
// can begin just before the limit.
#if defined(ARDUINO_ARCH_ESP32)
constexpr uint32_t kLimitMs = 12000;
#else
constexpr uint32_t kLimitMs = 20000;
#endif

// Started with the first byte of an answer; the clock may wrap around.
class Limit {
 public:
  explicit Limit(uint32_t now) : start_(now) {}
  bool over(uint32_t now) const { return now - start_ >= kLimitMs; }
 private:
  uint32_t start_;
};

// ESP8266: bytes to send, for the web server's send(). When the limit is
// reached there are no more bytes, which ends the core's copy loop
// (StreamSend.cpp, core 3.1.2: it asks available() in every round, also
// while the client takes nothing). `Source` is the core's StreamConstPtr,
// `Clock` its millis().
template <class Source, unsigned long (*Clock)()>
class LimitedSource : public Source {
 public:
  LimitedSource(const char* data, size_t size) : Source(data, size), limit_(Clock()) {}
  size_t peekAvailable() override { return limit_.over(Clock()) ? 0 : Source::peekAvailable(); }
  int available() override { return int(peekAvailable()); }
  bool allSent() { return Source::peekAvailable() == 0; }
 private:
  const Limit limit_;
};

// ESP32: sends `size` bytes at `data` in pieces of `piece` bytes, because
// that core sends a whole block without a look at the clock. Returns true
// when all of it was sent.
//   client.write(data, count)  returns the bytes taken
//   clock()                    the time in milliseconds
template <class Client, class Clock>
bool sendPieces(Client& client, Clock clock, const uint8_t* data, size_t size, size_t piece) {
  const Limit limit(clock());
  for (size_t done = 0; done < size;) {
    const size_t count = std::min(piece, size - done);
    if (limit.over(clock()) || client.write(data + done, count) != count) return false;
    done += count;
  }
  return true;
}

}  // namespace answer
