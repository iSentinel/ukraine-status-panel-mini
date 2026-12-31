// Host test of RequestGuard.h: the limits of a request to the web page of the
// ESP32 boards (issue #136). The connection, the clock and the web page are
// made up. The reads follow the web server of the core (arduino-esp32 3.3.13,
// WebServer/src/Parsing.cpp), which needs the board to build.
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "RequestGuard.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>

namespace {
using portalbody::Verdict;

uint32_t g_now = 0;

// The connection as the core gives it: one byte arrives every `everyMs`.
struct FakeClient {
  std::string data;
  size_t at = 0;
  uint32_t everyMs = 0;
  uint32_t arrived = 0;   // when the last byte came
  bool open = true;

  virtual ~FakeClient() = default;
  bool ready() const { return open && at < data.size() && g_now - arrived >= everyMs; }
  virtual int available() { return ready() ? int(everyMs ? 1 : data.size() - at) : 0; }
  virtual int peek() { return ready() ? uint8_t(data[at]) : -1; }
  virtual int read() {
    if (!ready()) return -1;
    arrived = g_now;
    return uint8_t(data[at++]);
  }
  virtual int read(uint8_t* to, size_t size) {
    size_t n = 0;
    for (int c; n < size && (c = FakeClient::read()) >= 0;) to[n++] = uint8_t(c);
    return int(n);
  }
  bool connected() const { return open; }
  void stop() { open = false; }
};

// The web page: what was asked and what was refused.
struct Page {
  bool upload = false;       // the request goes to /update
  bool file = false;         // the file of a form is being read
  int refusals = 0;
  Verdict last = Verdict::Accept;
  size_t drained = 0;        // bytes that the refusal still found
};
Page g_page;

struct Rules {
  static uint32_t now() { return g_now; }
  static bool headersFit(const reqrules::Headers& h);
  static uint32_t bodyMs() { return g_page.upload ? 300000 : 3000; }
  static bool takingFile() { return g_page.file; }
  static void refuse(Verdict verdict);
};
using Guarded = reqguard::GuardedClient<FakeClient, Rules>;
Guarded g_client;

bool Rules::headersFit(const reqrules::Headers& h) {
  switch (reqrules::checkHeaders(h, true, g_page.upload)) {
    case reqrules::HeadersVerdict::Accept: return true;
    case reqrules::HeadersVerdict::FormRefused: refuse(Verdict::FormRefused); break;
    default: refuse(Verdict::BadLength);
  }
  return false;
}
// Like refuseBody(): reads what has arrived, then closes the connection.
void Rules::refuse(Verdict verdict) {
  ++g_page.refusals;
  g_page.last = verdict;
  uint8_t scrap[64];
  while (g_client.available() > 0) g_page.drained += size_t(g_client.read(scrap, sizeof(scrap)));
  g_client.stop();
}

enum class Line { Ok, TimedOut };

// readLineWithLimit() of the core: at most 2 s for one line.
Line readLine(std::string& line) {
  line.clear();
  for (const uint32_t start = g_now; g_now - start < 2000;) {
    const int c = g_client.read();
    if (c < 0) {
      ++g_now;
      continue;
    }
    if (c == '\r') {
      int next;
      while ((next = g_client.peek()) < 0 && g_now - start < 2000) ++g_now;
      if (next == '\n') g_client.read();
      return Line::Ok;
    }
    line += char(c);
  }
  return Line::TimedOut;
}

// Starts a request and reads its first line and headers as the core does.
void begin(const std::string& request, bool upload = false, uint32_t everyMs = 0) {
  g_page = Page();
  g_page.upload = upload;
  FakeClient next;
  next.data = request;
  next.everyMs = everyMs;
  next.arrived = g_now;
  g_client = next;
  std::string line;
  assert(readLine(line) == Line::Ok);
  do assert(readLine(line) == Line::Ok);
  while (line.find(':') != std::string::npos);
}

// readBytesWithTimeout() of the core: up to 5 s for every gap.
std::string readBody(size_t length) {
  std::string body;
  while (body.size() < length) {
    int tries = 5000, there;
    while ((there = g_client.available()) == 0 && tries--) ++g_now;
    if (there <= 0) break;
    uint8_t piece[512];
    const size_t want = std::min({size_t(there), length - body.size(), sizeof(piece)});
    body.append(reinterpret_cast<char*>(piece), size_t(g_client.read(piece, want)));
  }
  return body;
}

std::string post(const std::string& headers, const std::string& body = "") {
  return "POST /api/x HTTP/1.1\r\nHost: panel\r\n" + headers + "\r\n" + body;
}

bool refusedAs(Verdict verdict) {
  return g_page.refusals == 1 && g_page.last == verdict && !g_client.connected();
}

void lengths() {
  begin(post("Content-Length: 5\r\n", "hello"));
  assert(!g_page.refusals && readBody(5) == "hello");
  begin(post(""));
  assert(!g_page.refusals);
  const std::string spaces(200, ' ');
  begin(post("CONTENT-LENGTH:" + spaces + "5\r\n", "hello"));   // allowed, and seen whole
  assert(!g_page.refusals && readBody(5) == "hello");
  for (const std::string& bad :
       {std::string("Content-Length: 5\r\nContent-Length: 5\r\n"), std::string("Content-Length: 5x\r\n"),
        std::string("Content-Length: -5\r\n"), std::string("Content-Length:\r\n"),
        "content-length:" + spaces + "5x\r\n", std::string("Content-Length: 5\r\ncontent-length: 900\r\n"),
        std::string("no colon here\r\nContent-Length: 5\r\n\r\n")}) {
    begin(post(bad, "hello"));
    assert(refusedAs(Verdict::BadLength));
    assert(g_page.drained >= 5);   // what was sent is read, so the answer arrives
    const uint32_t start = g_now;
    assert(readBody(5).empty() && g_now == start);   // no wait after the refusal
  }
  // The text of a long header is not taken for another header.
  begin(post("X-Note: " + std::string(90, 'a') + "content-length: 9x\r\nContent-Length: 5\r\n", "hello"));
  assert(!g_page.refusals);
}

void formAddress() {
  for (const char* type : {"Content-Type: multipart/form-data; boundary=b\r\n",
                           "content-type:\t  Multipart/mixed; boundary=b\r\n"}) {
    begin(post(type, "--b\r\n"));
    assert(refusedAs(Verdict::FormRefused));
    // The core now looks for the first boundary: three empty lines, no wait.
    const uint32_t start = g_now;
    std::string line;
    for (int i = 0; i < 3; ++i) assert(readLine(line) == Line::Ok && line.empty());
    assert(g_now == start && !g_client.available() && !g_client.connected());
    begin(post(type, "--b\r\n"), true);
    assert(!g_page.refusals && readLine(line) == Line::Ok && line == "--b");
  }
}

const char* const kForm = "Content-Type: multipart/form-data; boundary=b\r\n";

void formText() {
  std::string lines;
  while (lines.size() < 20000) lines += "short line\r\n";
  begin(post(kForm, lines), true);
  std::string line;
  size_t taken = 0;
  while (g_client.connected()) {
    assert(readLine(line) == Line::Ok);
    taken += line.size() + 2;
  }
  assert(refusedAs(Verdict::TooLarge) && taken <= reqguard::kFormTextBytes + 12);
  // The file itself does not count.
  begin(post(kForm, std::string(200000, 'f') + "\r\n--b--\r\n"), true);
  g_page.file = true;
  for (int i = 0; i < 200000; ++i) assert(g_client.read() == 'f');
  g_page.file = false;
  assert(readLine(line) == Line::Ok && readLine(line) == Line::Ok && line == "--b--");
  assert(!g_page.refusals);
}

void bodyTime() {
  // One byte every second never lets the 5 s of the core run out.
  begin(post("Content-Length: 500\r\n"));
  g_client.data += std::string(500, 'x');
  g_client.everyMs = 1000;
  uint32_t start = g_now;
  assert(readBody(500).size() < 5 && refusedAs(Verdict::SlowRequest) && g_now - start == 3000);
  // A settings body that needs 2 s is taken.
  begin(post("Content-Length: 200\r\n"));
  g_client.data += std::string(200, 'x');
  g_client.everyMs = 10;
  assert(readBody(200).size() == 200 && !g_page.refusals);
  // The firmware file has more time, but not without end; then it is cut.
  begin(post(kForm), true);
  g_client.data += std::string(100000, 'f');
  g_client.everyMs = 1000;
  g_page.file = true;
  start = g_now;
  int got = 0;
  while (g_client.connected()) {
    if (g_client.read() >= 0) ++got;
    ++g_now;
  }
  assert(refusedAs(Verdict::SlowRequest) && g_now - start <= 300002 && got > 290);
  assert(g_client.read() == -1);   // no made-up bytes for the file
}

void nextConnection() {
  begin(post("Content-Length: 5x\r\n"));
  assert(g_page.refusals == 1);
  begin(post("Content-Length: 5\r\n", "hello"));
  assert(!g_page.refusals && readBody(5) == "hello");
}
}  // namespace

int main() {
  lengths();
  formAddress();
  formText();
  bodyTime();
  nextConnection();
  std::puts("test_request_guard: OK");
}
