// Host test of AnswerLimit.h: one answer of the web page has a time limit as
// a whole, headers and last chunk included, not only for each piece the
// browser takes (audit A04). The clock and the network are made up; the
// order of the steps is the one of sendBytes() and PortalStream in
// WebPortal.cpp, which need the board to build.
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "AnswerLimit.h"
#include "JsonStream.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

unsigned long g_now = 0;
unsigned long now() { return g_now; }

const std::string kPage(72000, 'x');   // about the size of the settings page

// The parts of the core's StreamConstPtr that LimitedSource uses.
struct FakeSource {
  FakeSource(const char*, size_t size) : left(size) {}
  virtual ~FakeSource() = default;
  virtual size_t peekAvailable() { return left; }
  virtual int available() { return int(peekAvailable()); }
  size_t left;
};
using Source = answer::LimitedSource<FakeSource, now>;

#if !defined(ARDUINO_ARCH_ESP32)   // only the ESP8266 sends this way
// The copy loop of the ESP8266 core 3.1.2 (Stream::SendGenericRegular): the
// client takes `take` bytes every `everyMs`; nothing taken for `stallMs`
// ends it. Returns how long it ran.
unsigned long coreSend(Source& source, size_t take, unsigned long everyMs, unsigned long stallMs) {
  const unsigned long start = g_now;
  unsigned long last = g_now;
  while (source.available()) {
    if (g_now - last >= everyMs) {
      source.left -= std::min(take, source.left);
      last = g_now;
    } else if (g_now - last >= stallMs) {
      break;
    }
    ++g_now;
  }
  return g_now - start;
}

void esp8266Source() {
  // A usual browser: everything is sent.
  Source quick(answer::Limit(now()), kPage.data(), kPage.size());
  assert(coreSend(quick, 1072, 5, 4000) < 1000 && quick.allSent());
  // A slow one that still ends in time is not cut.
  Source slow(answer::Limit(now()), kPage.data(), kPage.size());
  assert(coreSend(slow, 1072, 250, 4000) < answer::kLimitMs && slow.allSent());
  // One that takes a little just before every wait ends: without the limit
  // this page would hold the panel for more than four minutes.
  Source trickle(answer::Limit(now()), kPage.data(), kPage.size());
  assert(coreSend(trickle, 1072, 3900, 4000) == answer::kLimitMs && !trickle.allSent());
  // One that takes nothing at all ends as before.
  Source silent(answer::Limit(now()), kPage.data(), kPage.size());
  assert(coreSend(silent, 1072, 100000, 4000) == 4000 && !silent.allSent());
  // The time the headers took counts too.
  const answer::Limit limit(now());
  g_now += 5000;
  Source late(limit, kPage.data(), kPage.size());
  assert(coreSend(late, 1072, 3900, 4000) == answer::kLimitMs - 5000 && !late.allSent());
}
#endif

// The connection to one browser: a send buffer that the browser empties by
// `take` bytes every `everyMs`.
struct Network {
  size_t size = 5760;            // the send buffer
  size_t room = 5760;            // how much of it is free
  size_t take = 5760;
  unsigned long everyMs = 5;
  bool open = true;
  bool noMemory = false;         // there is room, but the core cannot use it
  unsigned long nextTake = 0;
  std::string got;

  void pass(unsigned long ms) {
    for (; ms; --ms) {
      if (++g_now < nextTake) continue;
      room = std::min(size, room + take);
      nextTake = g_now + everyMs;
    }
  }
  // A write of the core: it waits up to `stallMs` for a browser that takes
  // nothing, and starts this wait again after every byte taken.
  size_t coreWrite(const char* data, size_t count, unsigned long stallMs) {
    size_t done = 0;
    for (unsigned long waited = 0; open && done < count && waited < stallMs; ++waited) {
      const size_t fits = noMemory ? 0 : std::min(room, count - done);
      if (fits) {
        got.append(data + done, fits);
        room -= fits;
        done += fits;
        waited = 0;
      }
      if (done < count) pass(1);
    }
    return done;
  }
};
Network g_net;
constexpr unsigned long kCoreWaitMs = 10000;   // the longest wait of a core

struct FakeLink {
  static bool hasRoom(size_t count) {
    if (!g_net.open || g_net.room >= count) return true;
    g_net.pass(1);
    return false;
  }
  static size_t write(const uint8_t* data, size_t count) {
    return g_net.coreWrite(reinterpret_cast<const char*>(data), count, kCoreWaitMs);
  }
  static void abandon() { g_net.open = false; }
};
using Client = answer::LimitedClient<FakeLink, now>;

const std::string kHeaders(300, 'h');
const std::string kLastChunk = "0\r\n\r\n";

// What one answer did: its time in milliseconds, and whether it is complete.
struct Outcome {
  unsigned long ms;
  bool complete;
};

// The page or the settings on the ESP32, as sendBytes() does it.
Outcome sendPage(const Network& network) {
  g_net = network;
  const unsigned long start = g_now;
  Client client(4000);
  client.readyOrAbandon(512);
  g_net.coreWrite(kHeaders.data(), kHeaders.size(), kCoreWaitMs);
  const bool sent = client.sendAll(reinterpret_cast<const uint8_t*>(kPage.data()), kPage.size(), 1436);
  if (!sent) client.abandon();
  assert(!sent || g_net.got == kHeaders + kPage);
  return {g_now - start, sent};
}

// The status or the Wi-Fi scan on any board, as PortalStream does it.
Outcome sendStatus(const Network& network) {
  g_net = network;
  const unsigned long start = g_now;
  Client client(1500);
  smalltv::ChunkedSink<Client> sink(client);
  smalltv::PieceWriter<smalltv::kReplyPiece> out(sink);
  client.readyOrAbandon(512);
  g_net.coreWrite(kHeaders.data(), kHeaders.size(), kCoreWaitMs);
  for (int i = 0; i < 400 && out.sent(); ++i) smalltv::jsonout::raw(out, "\"value\":1,");
  out.flush();
  const bool sent = smalltv::endReply(out, sink) && client.readyOrAbandon(kLastChunk.size());
  if (sent) g_net.coreWrite(kLastChunk.data(), kLastChunk.size(), kCoreWaitMs);
  const bool complete = sent && g_net.got.size() > 4000 &&
                        g_net.got.compare(g_net.got.size() - 5, 5, kLastChunk) == 0;
  return {g_now - start, complete};
}

// A browser that takes `take` bytes every `everyMs`; `room` bytes of the
// send buffer are free at the start.
Network browser(size_t take, unsigned long everyMs, size_t room = 5760, size_t size = 5760) {
  Network network;
  network.size = size;
  network.room = room;
  network.take = take;
  network.everyMs = everyMs;
  network.nextTake = g_now + everyMs;
  return network;
}

void wholeAnswers() {
  for (const auto send : {sendPage, sendStatus}) {
    // A usual browser gets everything.
    Outcome done = send(browser(1436, 5));
    assert(done.complete && done.ms < 1000);
    // One that takes nothing: given up after the wait for it.
    done = send(browser(0, 1000, 1072, 1072));
    assert(!done.complete && done.ms <= 4000);
    // The buffer is still full of the answer before, and the browser takes
    // one byte a second: also the headers must not wait for minutes.
    done = send(browser(1, 1000, 0));
    assert(!done.complete && done.ms <= 4000);
    // The network has no memory: one wait of the core comes on top.
    Network full = browser(1436, 5);
    full.noMemory = true;
    done = send(full);
    assert(!done.complete && done.ms <= answer::kLimitMs + kCoreWaitMs);
  }
}

// Takes a little just before every wait ends: the limit ends the answer.
void trickle() {
  Outcome done = sendPage(browser(1436, 3900));
  assert(!done.complete && done.ms == answer::kLimitMs);
  // The small send buffer of the ESP8266: 1072 bytes.
  // The browser takes a little more than one framed piece at a time.
  done = sendStatus(browser(smalltv::kReplyPiece + 12, 1400, 1072, 1072));
  assert(!done.complete && done.ms == answer::kLimitMs);
}

// The last write may start just before the limit; nothing starts after it.
void lastWrite() {
  g_net = browser(5760, 5);
  Client client(4000);
  g_net.pass(answer::kLimitMs - 1);
  g_net.noMemory = true;
  const unsigned long start = g_now;
  assert(client.write(reinterpret_cast<const uint8_t*>(kPage.data()), 128) == 0);
  assert(g_now - start == kCoreWaitMs);
  g_net.noMemory = false;
  assert(!client.ready(1));
}

// A connection whose wait takes time and then finds room.
struct SlowLink {
  static unsigned long waitMs;   // how long one wait takes
  static int refusals;           // so many waits find no room first
  static int writes;
  static bool abandoned;
  static bool hasRoom(size_t) {
    g_now = uint32_t(g_now + waitMs);   // 32 bits, as on the board
    return refusals-- <= 0;
  }
  static size_t write(const uint8_t*, size_t count) {
    ++writes;
    return count;
  }
  static void abandon() { abandoned = true; }
  static void set(unsigned long wait, int refused) {
    waitMs = wait;
    refusals = refused;
    writes = 0;
    abandoned = false;
  }
};
unsigned long SlowLink::waitMs = 0;
int SlowLink::refusals = 0;
int SlowLink::writes = 0;
bool SlowLink::abandoned = false;
using SlowClient = answer::LimitedClient<SlowLink, now>;

// Room that is found only after a limit starts no write (issue 475).
// `before` ms of the answer have passed when the first wait begins.
void lateRoomCase(uint32_t start, unsigned long before, unsigned long wait, int refused, bool inTime) {
  const uint8_t byte = 0;
  g_now = start;
  SlowClient piece(4000);
  g_now = uint32_t(start + before);
  SlowLink::set(wait, refused);
  assert(piece.write(&byte, 1) == (inTime ? 1u : 0u));
  assert(SlowLink::writes == (inTime ? 1 : 0));
  // The headers and the last chunk: too late gives the connection up.
  g_now = start;
  SlowClient headers(4000);
  g_now = uint32_t(start + before);
  SlowLink::set(wait, refused);
  assert(headers.readyOrAbandon(1) == inTime && SlowLink::abandoned == !inTime);
}

void lateRoom() {
  // The last start lets the clock wrap around inside the wait.
  for (const uint32_t start : {uint32_t(0), uint32_t(5000), uint32_t(0) - answer::kLimitMs + 5, uint32_t(0) - 2000}) {
    // The limit of the whole answer: 10 ms are left.
    lateRoomCase(start, answer::kLimitMs - 10, 9, 0, true);
    lateRoomCase(start, answer::kLimitMs - 10, 10, 0, false);
    lateRoomCase(start, answer::kLimitMs - 10, 45, 0, false);
    // The wait for a browser that takes nothing: 4000 ms, 80 waits of 50.
    lateRoomCase(start, 0, 50, 78, true);
    lateRoomCase(start, 0, 50, 79, false);
  }
  // A new answer after a refused one has its whole time again.
  lateRoomCase(uint32_t(g_now), 0, 50, 0, true);
}

void clockWraps() {
  const uint32_t start = UINT32_MAX - 5;
  const answer::Limit limit(start);
  assert(!limit.over(start) && !limit.over(start + answer::kLimitMs - 1));
  assert(limit.over(start + answer::kLimitMs));
}

}  // namespace

int main() {
#if !defined(ARDUINO_ARCH_ESP32)
  esp8266Source();
#endif
  wholeAnswers();
  trickle();
  lastWrite();
  lateRoom();
  clockWraps();
  std::puts("answer limit: ok");
}
