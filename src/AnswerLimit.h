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

// The limit for one whole answer, headers included. After it no new piece is
// started, but the last write of the core may still wait when the network has
// no memory left: up to 5 s on the ESP8266 and up to 10 s on the ESP32. That
// is why the limit of the ESP32 is shorter.
//
// This is not a promise that an alert check is never later than that: other
// answers and other downloads can come right before it or after it.
#if defined(ARDUINO_ARCH_ESP32)
constexpr uint32_t kLimitMs = 12000;
#else
constexpr uint32_t kLimitMs = 20000;
#endif

// Started before the headers of an answer; the clock may wrap around.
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
  LimitedSource(const Limit& limit, const char* data, size_t size) : Source(data, size), limit_(limit) {}
  size_t peekAvailable() override { return limit_.over(Clock()) ? 0 : Source::peekAvailable(); }
  int available() override { return int(peekAvailable()); }
  bool allSent() { return Source::peekAvailable() == 0; }
 private:
  const Limit limit_;
};

// Writes to the browser within the limit. The core's own write waits for a
// slow browser without a look at the clock. So here a piece is written only
// when the network has room for all of it, and the core has nothing to wait
// for. `Link` is the connection:
//   hasRoom(count)      true when `count` bytes fit now; may wait a moment
//   write(data, count)  returns the bytes taken
//   abandon()           gives the connection up
template <class Link, unsigned long (*Clock)()>
class LimitedClient {
 public:
  // `stallMs`: how long to wait for a browser that takes nothing.
  explicit LimitedClient(uint32_t stallMs) : limit_(Clock()), stallMs_(stallMs) {}
  const Limit& limit() const { return limit_; }
  // Waits for room for `count` bytes; false when the answer must be given up.
  // The clock is read again after every wait: hasRoom() may take a while (up
  // to 50 ms on the ESP32), and no write may start after a limit (issue 475).
  bool ready(size_t count) {
    const uint32_t start = Clock();
    while (!limit_.over(Clock())) {
      const bool room = Link::hasRoom(count);
      const uint32_t now = Clock();
      if (limit_.over(now) || now - start >= stallMs_) return false;
      if (room) return true;
    }
    return false;
  }
  // The same before a write of the web server itself (the headers, the last
  // chunk): without room the connection is given up, and that write ends at
  // once.
  bool readyOrAbandon(size_t count) {
    if (ready(count)) return true;
    abandon();
    return false;
  }
  size_t write(const uint8_t* data, size_t count) { return ready(count) ? Link::write(data, count) : 0; }
  // Sends `size` bytes in pieces of `piece` bytes; true when all were sent.
  bool sendAll(const uint8_t* data, size_t size, size_t piece) {
    for (size_t done = 0; done < size;) {
      const size_t count = std::min(piece, size - done);
      if (write(data + done, count) != count) return false;
      done += count;
    }
    return true;
  }
  void abandon() { Link::abandon(); }
 private:
  const Limit limit_;
  const uint32_t stallMs_;
};

}  // namespace answer
