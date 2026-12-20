"""Exercise the firmware byte loop and both deadline wrappers with mock TLS."""
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "src/MiniClient.cpp").read_text(encoding="utf-8")

MOCK = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include "MiniHttpBody.h"

static uint32_t now, checks, waits;
uint32_t millis() { ++checks; return now; }
void delay(unsigned ms) { ++waits; now += ms; assert(waits < 10); }
struct DeadlineState { uint32_t start, budget; };
struct MockTLS {
  int left = 0, polls = 0, reads = 0, advance = 0;
  bool alive = true;
  const char *wire = nullptr;
  virtual int available() { ++polls; now += advance; return left; }
  virtual int read() {
    ++reads;
    if (left-- <= 0) return -1;
    return wire ? *wire++ : 'x';
  }
  virtual uint8_t connected() { return alive; }
};
using NetworkClientSecure = MockTLS;
using WiFiClientSecure = MockTLS;
struct DeadlineClient final : MockTLS {
  DeadlineState state_ {0, 100};
"""

CASES = r"""
int main() {
  DeadlineClient c;
  BodyReader r(c);
  c.left = 65536;
  static char data[65536];
  assert(uspmini::readHttpBody(r, 65536, false, data, sizeof(data)) == 65536);
  assert(c.reads == 65536 && c.polls == 65536 && waits == 0);
  for (char b : data) assert(b == 'x');
  printf("65536 bytes, %u clock checks\n", checks);
  assert(checks == 2 * 65536);

  // Deadline reached with unread bytes already available.
  now = 100;
  c.left = 1;
  assert(r.next() == -1 && c.polls == 65536 && c.reads == 65536);

  // Time runs out inside available(). Do not call the TLS read.
  now = 99;
  c.advance = 1;
  assert(r.next() == -1 && c.reads == 65536 && waits == 0);

  // Disconnected socket, then a stalled connection across clock wrap.
  c.advance = c.left = 0;
  c.alive = false;
  now = 0;
  assert(r.next() == -1 && waits == 0);
  c.alive = true;
  now = UINT32_MAX - 1;
  c.state_ = {now, 3};
  assert(r.next() == -1 && waits == 3 && now == 1);

  // A peer that stalls halfway through a fixed-length body cannot extend the deadline.
  c.state_ = {now, 2};
  c.left = 2;
  assert(uspmini::readHttpBody(r, 4, false, data, sizeof(data)) == -1);
  assert(waits == 5 && now == 3);

  c.state_ = {now, 5};
  c.wire = "2\r\nAB\r\n0\r\n\r\n";
  c.left = 12;
  assert(uspmini::readHttpBody(r, -1, true, data, sizeof(data)) == 2);
  assert(data[0] == 'A' && data[1] == 'B' && c.left == 0);
}
"""


def main():
    """Compile the real inline methods against a deterministic transport."""
    reader = SOURCE.split("class BodyReader {", 1)[1].split("\n};", 1)[0]
    clients = SOURCE.split("class DeadlineClient final : ")[1:]
    assert len(clients) == 2
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "body"
        for client in clients:
            block = client.split("\n};", 1)[0]
            methods = re.findall(
                r"^  (?:bool expired|int available|uint8_t connected|int read)"
                r"\(\) [^\n]+", block, re.MULTILINE
            )
            assert len(methods) == 4
            code = MOCK + "\n".join(methods) + "\n};\nclass BodyReader {"
            code += reader + "\n};\n" + CASES
            subprocess.run(
                ["g++", "-std=c++17", "-Os", "-Wall", "-Wextra", "-Werror",
                 "-I", ROOT / "src", "-x", "c++", "-", "-o", exe],
                input=code, text=True, check=True,
            )
            subprocess.run([exe], check=True)


if __name__ == "__main__":
    main()
