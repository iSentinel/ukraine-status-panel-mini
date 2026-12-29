#include "MiniAida64Session.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <type_traits>

using namespace uspmini;
static const std::string headers = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n";

struct Port : Aida64Port {
  Aida64Connect result = Aida64Connect::Pending;
  std::string data;
  size_t pos = 0, reads = 0;
  int begins = 0, closes = 0;
  bool live = true;
  Aida64Connect begin() override { ++begins; return result; }
  Aida64Connect poll() override { return result; }
  // Exercise a transport that delivers only one byte per call.
  size_t read(uint8_t* out, size_t capacity) override {
    ++reads;
    if (!capacity || pos == data.size()) return 0;
    out[0] = uint8_t(data[pos++]);
    return 1;
  }
  bool connected() override { return live; }
  void close() override { ++closes; pos = data.size(); }
};

static_assert(!std::is_destructible<Aida64Port>::value, "ports are borrowed");
static_assert(std::is_destructible<Port>::value, "concrete ports own cleanup");

static void outageAndRecovery() {
  Port p;
  p.result = Aida64Connect::Failed;
  Aida64Session s;
  // Start just before millis() wraps. Simulate 24 hours at 5 ms per pass.
  const uint32_t start = 0xffffff00u;
  for (uint32_t t = 0; t < 86400000u; t += 5)
    s.service(start + t, true, p);
  assert(p.begins == 2882 && p.reads == 0 && p.closes == p.begins);
  assert(s.problem() == Aida64Problem::Connect);
  uint32_t now = start + 86400000u;
  now += s.retryInMs(now);
  s.service(now, true, p, false);
  assert(p.begins == 2882);  // alert deadline still wins
  p.result = Aida64Connect::Ready;
  p.data = headers + "data: X|CPU_LOAD 999%{|}\n\n";
  s.service(++now, true, p);
  assert(!s.fresh(now) && !s.retryInMs(now));
  now += Aida64Session::kStaleMs;
  s.service(now, true, p);
  assert(s.problem() == Aida64Problem::Stale && s.retryInMs(now) == 30000);
  p.data += headers + "data: X|CPU_LOAD 0%{|}\n\n";
  now += 30000;
  s.service(now, true, p);
  assert(s.fresh(now) && s.problem() == Aida64Problem::None);
  assert(s.frames() == 1 && s.sample().valid == 1 && !s.sample().values[0]);
  for (unsigned i = 0; i < 60; ++i) {
    p.data += "data: X|CPU_LOAD 42%{|}\n\n";
    s.service(++now, true, p);
    assert(s.fresh(now) && s.problem() == Aida64Problem::None);
    assert(s.frames() == i + 2 && s.sample().values[0] == 4200);
  }
  p.live = false;
  s.service(++now, true, p);
  assert(s.problem() == Aida64Problem::Closed && s.retryInMs(now) == 5000);
  assert(!s.fresh(now) && s.sample().valid == 0);
  std::puts("PASS: simulated 24h offline, 2882 attempts, recovery after rollover");
}

static void backoff() {
  Port p;
  Aida64Session s;
  uint32_t now = 0xfffffff0u;
  p.result = Aida64Connect::Failed;
  for (uint32_t wait : {5000u, 10000u, 20000u, 30000u, 30000u}) {
    s.service(now, true, p);
    assert(s.retryInMs(now) == wait && !s.fresh(now));
    const int attempts = p.begins;
    now += wait;
    s.service(now - 1, true, p);
    assert(p.begins == attempts && s.retryInMs(now - 1) == 1);
  }
  s.service(now, false, p);
  assert(s.retryInMs(now) == 0 && s.problem() == Aida64Problem::None);
  p.result = Aida64Connect::Ready;
  p.data = headers + "data: X|CPU_LOAD 42%{|}\n";
  s.service(now, true, p);
  p.live = false;
  s.service(++now, true, p);
  assert(s.retryInMs(now) == 5000);
  p.live = true;
  p.data += "\n";
  now += 5000;
  s.service(now, true, p);
  assert(!s.fresh(now));  // a disconnected frame cannot finish on a new socket
  p.data += headers + "data: X|RAM_LOAD 15%{|}\n\n";
  s.service(++now, true, p);
  assert(s.fresh(now) && s.sample().valid == 8);
}

struct BulkPort : Port {
  size_t calls = 0, limit = 32;
  size_t read(uint8_t* out, size_t capacity) override {
    ++calls;
    assert(capacity <= 32);
    size_t n = 0;
    while (n < capacity && n < limit && pos < data.size())
      out[n++] = uint8_t(data[pos++]);
    return n;
  }
};

static void freshnessAfterInvalidFrame() {
  Port p;
  p.result = Aida64Connect::Ready;
  p.data = headers + "data: X|FPS 0 FPS{|}\n\n";
  Aida64Session s;
  s.service(100, true, p);
  assert(s.fresh(100) && s.sample().valid == 128 && s.fps().count() == 0);
  p.data += "data: X|CPU_LOAD 101%{|}\n\n";
  s.service(200, true, p);
  assert(s.frames() == 1 && s.ageMs(200) == 100);
  assert(s.fresh(100 + s.kStaleMs - 1) && !s.fresh(100 + s.kStaleMs));
  s.service(100 + s.kStaleMs, true, p);
  assert(s.problem() == Aida64Problem::Stale && !s.sample().valid);
  assert(s.ageMs(100 + s.kStaleMs) == UINT32_MAX);
}

static void oversizedRead() {
  struct BadPort : Port {
    size_t read(uint8_t*, size_t capacity) override { return capacity + 1; }
  } p;
  p.result = Aida64Connect::Ready;
  Aida64Session s;
  s.service(0, true, p);
  assert(p.closes == 1 && s.frames() == 0 && !s.fresh(0));
  assert(s.link() == Aida64Link::Waiting && s.problem() == Aida64Problem::Closed);
  assert(s.retryInMs(0) == Aida64Session::kRetryMs);
}

static void bulkRead() {
  for (size_t limit = 1; limit <= 32; ++limit) {
    BulkPort p;
    p.limit = limit;
    p.result = Aida64Connect::Ready;
    p.data = headers + "data: X|CPU_LOAD 42%{|}Y|FPS 60 FPS{|}\n\n";
    Aida64Session s;
    s.service(0, true, p, true, false);
    assert(p.calls == 0 && p.pos == 0);
    s.service(1, true, p);
    assert(s.frames() == 1 && s.sample().valid == 129);
    assert(s.sample().values[0] == 4200 && s.sample().values[7] == 6000);
    assert(p.reads == 0);
    p.data += std::string(256, 'x');
    const size_t before = p.pos;
    const size_t calls = p.calls;
    s.service(2, true, p);
    assert(p.pos - before == 128);
    if (limit == 32) assert(p.calls - calls == 4);
  }
}

// A frame as the ready profile makes it on a real PC: several sensors for
// one label, "N/A" for a sensor the PC lacks, and the two GPU readings in
// the upper bits of the mask (places 8 and 9). It arrives over many calls
// because one call reads at most kReadBudget bytes.
static void profileFrame() {
  BulkPort p;
  p.limit = 32;
  p.result = Aida64Connect::Ready;
  p.data = headers +
      "data: Page1|{|}S1|CPU_LOAD 7%{|}S2|CPU_TEMP 60 C{|}S3|CPU_TEMP N/A C{|}"
      "S4|CPU_TEMP N/A C{|}S5|CPU_POWER 25.50 W{|}S6|CPU_POWER N/A W{|}"
      "S7|RAM_LOAD 21%{|}S8|SSD_TEMP 41 C{|}S9|SSD_TEMP 34 C{|}"
      "S10|NET_RX 0.0 KB/s{|}S11|NET_RX 1025.5 KB/s{|}S12|NET_TX 0.0 KB/s{|}"
      "S13|NET_TX 15.0 KB/s{|}S14|FPS 0 FPS{|}S15|GPU_LOAD 64%{|}"
      "S16|GPU_TEMP 77 C{|}S17|GPU_TEMP N/A C{|}\n\n";
  Aida64Session s;
  uint32_t now = 0;
  while (!s.frames() && now < 100) s.service(++now, true, p);
  assert(s.frames() == 1 && s.fresh(now));
  const Aida64Sample& got = s.sample();
  assert(got.valid == 0x3ff);
  const int32_t expected[kAidaReadings] = {700, 6000, 2550, 2100, 4100,
                                           102550, 1500, 0, 6400, 7700};
  for (unsigned i = 0; i < kAidaReadings; ++i) assert(got.values[i] == expected[i]);
}

static void problemJson() {
  const char* expected[] = {"\"\"", "\"connect\"", "\"timeout\"",
                            "\"closed\"", "\"stale\"", "\"reload\""};
  for (unsigned i = 0; i < 256; ++i) {
    const auto problem = static_cast<Aida64Problem>(i);
    assert(std::string(aida64ProblemJson(problem)) == expected[i < 6 ? i : 0]);
  }
}

struct InvalidCountPort : Port {
  using Port::read;
  size_t read(uint8_t*, size_t capacity) override { return capacity + 1; }
};

static void invalidBulkCount() {
  InvalidCountPort port;
  port.result = Aida64Connect::Ready;
  Aida64Session session;
  session.service(100, true, port);
  assert(session.link() == Aida64Link::Waiting);
  assert(session.problem() == Aida64Problem::Closed);
  assert(session.retryInMs(100) == 5000);
  assert(port.closes == 1);
  assert(session.frames() == 0 && !session.fresh(100));
}

// A pause for a download keeps the readings, opens the connection again at
// once and does not count as a failure.
static void pauseForDownload() {
  Port p;
  p.result = Aida64Connect::Ready;
  p.data = headers + "data: X|FPS 60 FPS{|}\n\ndata: X|FPS 6";
  Aida64Session s;
  while (p.pos < p.data.size()) s.service(100, true, p);
  s.pause(p);
  assert(p.closes == 1 && s.link() == Aida64Link::Off && s.fresh(200));
  s.pause(p);
  assert(p.closes == 1);   // closed already
  p.data += headers + "data: X|FPS 30 FPS{|}\n\n";
  while (p.pos < p.data.size()) s.service(300, true, p);
  assert(p.begins == 2 && s.frames() == 2 && s.retries() == 0);
  assert(s.problem() == Aida64Problem::None && s.fresh(300));
  // While it waits after a failure there is no connection to close.
  p.live = false;
  s.service(400, true, p);
  const int closes = p.closes;
  s.pause(p);
  assert(p.closes == closes && s.link() == Aida64Link::Waiting);
}

// One reading, then a PC that connects but sends no new one: pauses for
// downloads do not make the old reading new. `result`: the answer to the
// new connections, Ready (only headers follow) or Pending.
static void pausesKeepTheAge(uint32_t start, Aida64Connect result) {
  constexpr uint32_t kStep = 100, kPauseEvery = 10000;
  // A connection that does not open is given up, and the readings with it.
  const uint32_t freshMs = result == Aida64Connect::Ready
      ? Aida64Session::kStaleMs : kPauseEvery + Aida64Session::kConnectMs;
  Port p;
  p.result = Aida64Connect::Ready;
  p.data = headers + "data: X|CPU_LOAD 42%{|}\n\n";
  Aida64Session s;
  while (!s.frames()) s.service(start, true, p);
  for (uint32_t t = kStep; t <= 60000; t += kStep) {
    if (t % kPauseEvery == 0) {
      s.pause(p);
      p.result = result;
      if (result == Aida64Connect::Ready) p.data += headers;
    }
    s.service(start + t, true, p);
    const bool fresh = t < freshMs;
    assert(s.fresh(start + t) == fresh);
    assert(s.ageMs(start + t) == (fresh ? t : UINT32_MAX));
  }
  assert(s.frames() == 1);
  // A real new reading counts from its own time.
  uint32_t now = start + 60000 + s.retryInMs(start + 60000);
  p.result = Aida64Connect::Ready;
  p.data += headers + "data: X|CPU_LOAD 43%{|}\n\n";
  for (unsigned i = 0; i < 20 && s.frames() == 1; ++i) s.service(now, true, p);
  assert(s.frames() == 2 && s.sample().values[0] == 4300);
  assert(s.fresh(now) && s.ageMs(now + 700) == 700);
}

int main() {
  problemJson();
  invalidBulkCount();
  // 316 bytes before the two GPU readings, 332 with them (two samples).
  static_assert(sizeof(Aida64Session) <= 336, "AIDA64 session RAM budget");
  freshnessAfterInvalidFrame();
  profileFrame();
  oversizedRead();
  pauseForDownload();
  for (uint32_t start : {0u, UINT32_MAX - 5000u}) {
    pausesKeepTheAge(start, Aida64Connect::Ready);
    pausesKeepTheAge(start, Aida64Connect::Pending);
  }
  bulkRead();
  backoff();
  outageAndRecovery();
  Aida64Session session;
  Port port;
  session.service(0, false, port);
  assert(port.begins == 0);
  assert(session.frames() == 0 && session.retries() == 0);
  assert(session.ageMs(0) == UINT32_MAX);
  session.service(1, true, port, false);
  assert(port.begins == 0);
  session.service(1, true, port);
  assert(session.link() == Aida64Link::Connecting);
  assert(session.retryInMs(1) == 0);
  assert(session.ageMs(1) == UINT32_MAX);
  session.service(3001, true, port);
  assert(session.link() == Aida64Link::Waiting && port.closes == 1);
  assert(session.problem() == Aida64Problem::Timeout);
  assert(session.ageMs(3001) == UINT32_MAX);
  session.service(8000, true, port);
  assert(port.begins == 1);
  port.result = Aida64Connect::Ready;
  port.data = headers + std::string(120, 'x') + "\n\ndata: X|CPU_LOAD 13%{|}\n\n";
  port.pos = 0;
  session.service(8001, true, port);
  assert(port.reads == 128 && !session.fresh(8001));
  session.service(8002, true, port, true, false);
  assert(port.reads == 128);
  session.service(8002, true, port);
  assert(session.fresh(8002) && session.sample().values[0] == 1300);
  assert(session.retryInMs(8002) == 0);
  assert(session.frames() == 1 && session.retries() == 1);
  assert(session.ageMs(8102) == 100);
  session.service(23002, true, port);
  assert(!session.fresh(23002) && session.link() == Aida64Link::Waiting);
  assert(session.ageMs(23002) == UINT32_MAX);
  session.service(28002, true, port);
  assert(session.ageMs(28002) == UINT32_MAX);
  port.live = false;
  session.service(28003, true, port);
  assert(session.link() == Aida64Link::Waiting);
  session.service(28004, false, port);
  assert(session.link() == Aida64Link::Off);
  assert(session.frames() == 1 && session.retries() == 3);
  assert(session.ageMs(28004) == UINT32_MAX);
  Port wrap;
  wrap.result = Aida64Connect::Ready;
  wrap.data = headers + "data: X|CPU_LOAD 5%{|}\n\n";
  session.service(0xfffffff0u, true, wrap);
  assert(session.fresh(20));
  assert(session.ageMs(20) == 36 && session.frames() == 2);
  assert(!session.fresh(15000));
  Port reload;
  reload.result = Aida64Connect::Ready;
  reload.data = headers + "data: ReLoad\n\n";
  Aida64Session reloading;
  reloading.service(0, true, reload);
  assert(reloading.link() == Aida64Link::Waiting && !reloading.fresh(0));
  assert(reloading.problem() == Aida64Problem::Reload);
  assert(reload.closes == 1);
  assert(reloading.retries() == 1 && reloading.frames() == 0);
  std::printf("PASS: AIDA64 session; object=%zu bytes\n", sizeof(session));
}
