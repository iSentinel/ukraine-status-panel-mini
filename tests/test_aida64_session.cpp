#include "MiniAida64Session.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace uspmini;

struct Port : Aida64Port {
  Aida64Connect result = Aida64Connect::Pending;
  std::string data;
  size_t pos = 0, reads = 0;
  int begins = 0, closes = 0;
  bool live = true;
  Aida64Connect begin() override { ++begins; return result; }
  Aida64Connect poll() override { return result; }
  int read() override {
    ++reads;
    return pos < data.size() ? uint8_t(data[pos++]) : -1;
  }
  bool connected() override { return live; }
  void close() override { ++closes; pos = data.size(); }
};

int main() {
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
  session.service(3001, true, port);
  assert(session.link() == Aida64Link::Waiting && port.closes == 1);
  session.service(8000, true, port);
  assert(port.begins == 1);
  port.result = Aida64Connect::Ready;
  port.data = std::string(200, 'x') + "\n\ndata: X|CPU_LOAD 13%{|}\n\n";
  port.pos = 0;
  session.service(8001, true, port);
  assert(port.reads == 128 && !session.fresh(8001));
  session.service(8002, true, port, true, false);
  assert(port.reads == 128);
  session.service(8002, true, port);
  assert(session.fresh(8002) && session.sample().values[0] == 1300);
  assert(session.frames() == 1 && session.retries() == 1);
  assert(session.ageMs(8102) == 100);
  session.service(23002, true, port);
  assert(!session.fresh(23002) && session.link() == Aida64Link::Waiting);
  session.service(28002, true, port);
  port.live = false;
  session.service(28003, true, port);
  assert(session.link() == Aida64Link::Waiting);
  session.service(28004, false, port);
  assert(session.link() == Aida64Link::Off);
  assert(session.frames() == 1 && session.retries() == 3);
  assert(session.ageMs(28004) == UINT32_MAX);
  Port wrap;
  wrap.result = Aida64Connect::Ready;
  wrap.data = "data: X|CPU_LOAD 5%{|}\n\n";
  session.service(0xfffffff0u, true, wrap);
  assert(session.fresh(20));
  assert(session.ageMs(20) == 36 && session.frames() == 2);
  assert(!session.fresh(15000));
  Port reload;
  reload.result = Aida64Connect::Ready;
  reload.data = "data: ReLoad\n\n";
  Aida64Session reloading;
  reloading.service(0, true, reload);
  assert(reloading.link() == Aida64Link::Waiting && !reloading.fresh(0));
  assert(reload.closes == 1);
  assert(reloading.retries() == 1 && reloading.frames() == 0);
  std::printf("PASS: AIDA64 session; object=%zu bytes\n", sizeof(session));
}
