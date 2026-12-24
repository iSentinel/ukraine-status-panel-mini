// Host test of AnswerLimit.h: one answer of the web page has a time limit as
// a whole, not only for each piece the browser takes (audit A04).
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "AnswerLimit.h"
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
  Source quick(kPage.data(), kPage.size());
  assert(coreSend(quick, 1072, 5, 4000) < 1000 && quick.allSent());
  // A slow one that still ends in time is not cut.
  Source slow(kPage.data(), kPage.size());
  assert(coreSend(slow, 1072, 250, 4000) < answer::kLimitMs && slow.allSent());
  // One that takes a little just before every wait ends: without the limit
  // this page would hold the panel for more than four minutes.
  Source trickle(kPage.data(), kPage.size());
  assert(coreSend(trickle, 1072, 3900, 4000) == answer::kLimitMs && !trickle.allSent());
  // One that takes nothing at all ends as before.
  Source silent(kPage.data(), kPage.size());
  assert(coreSend(silent, 1072, 100000, 4000) == 4000 && !silent.allSent());
}

// A client of the ESP32 core: each piece takes `everyMs`; after `failAfter`
// pieces it takes nothing, and the core gives up after 10 s.
struct FakeClient {
  explicit FakeClient(unsigned long every, size_t fail = SIZE_MAX) : everyMs(every), failAfter(fail) {}
  unsigned long everyMs;
  size_t failAfter;
  std::string got;
  size_t writes = 0;
  size_t write(const uint8_t* data, size_t count) {
    if (writes++ >= failAfter) {
      g_now += 10000;
      return 0;
    }
    g_now += everyMs;
    got.append(reinterpret_cast<const char*>(data), count);
    return count;
  }
};

bool send(FakeClient& client, const std::string& text) {
  return answer::sendPieces(client, now, reinterpret_cast<const uint8_t*>(text.data()), text.size(), 1436);
}

void esp32Pieces() {
  std::string text;
  for (int i = 0; i < 20000; ++i) text += char('a' + i % 26);
  FakeClient quick(2);
  assert(send(quick, text) && quick.got == text);
  FakeClient none(2);
  assert(send(none, "") && !none.writes);
  // Trickle: ends at the limit, plus the piece on its way.
  FakeClient trickle(3900);
  unsigned long start = g_now;
  assert(!send(trickle, kPage) && g_now - start < answer::kLimitMs + 3900);
  // The client stops: no second wait.
  FakeClient gone(2, 3);
  start = g_now;
  assert(!send(gone, kPage) && gone.writes == 4 && g_now - start == 10006);
}

void clockWraps() {
  const uint32_t start = UINT32_MAX - 5;
  const answer::Limit limit(start);
  assert(!limit.over(start) && !limit.over(start + answer::kLimitMs - 1));
  assert(limit.over(start + answer::kLimitMs));
}

}  // namespace

int main() {
  esp8266Source();
  esp32Pieces();
  clockWraps();
  std::puts("answer limit: ok");
}
