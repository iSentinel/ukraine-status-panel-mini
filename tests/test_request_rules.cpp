// Host test of RequestRules.h: the bounds for the request line and the
// headers of a request to the web page (issue #95).
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "RequestRules.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

// A client with the bytes of `data`; `gapAt` > 0 makes the read find
// nothing once after that many bytes (a pause of the sender).
struct FakeClient {
  std::string data;
  size_t pos = 0;
  size_t gapAt = 0;
  bool gapDone = false;
  int read() {
    if (gapAt && pos == gapAt && !gapDone) {
      gapDone = true;
      return -1;
    }
    if (pos >= data.size()) return -1;
    return static_cast<unsigned char>(data[pos++]);
  }
};

// A clock that moves 1 ms on every wait.
struct Clock {
  uint32_t ms = 0;
};

reqrules::LineEnd readOne(FakeClient& client, std::string& out, Clock& clock,
                          uint32_t deadline = 0) {
  return reqrules::readLine(client, '\r', reqrules::kMaxLine, 1000, deadline, out,
                            [&] { return clock.ms; }, [&] { ++clock.ms; });
}

// A text that stops growing after `room` bytes, like a String without free
// memory: the byte that does not fit is dropped.
struct ShortText {
  size_t room;
  std::string data;
  ShortText& operator+=(char c) {
    if (data.size() < room) data += c;
    return *this;
  }
  size_t length() const { return data.size(); }
};

reqrules::Headers headersOf(std::initializer_list<const char*> lines) {
  reqrules::Headers h;
  for (const char* line : lines) reqrules::addHeader(h, line, strlen(line));
  return h;
}

}  // namespace

// A normal line ends at its mark; the mark is read but not kept, and a short
// pause of the sender does not end it.
static void testLineFound() {
  FakeClient client{"GET /api/status HTTP/1.1\r\n"};
  client.gapAt = 5;
  Clock clock;
  std::string line;
  assert(readOne(client, line, clock) == reqrules::LineEnd::Found);
  assert(line == "GET /api/status HTTP/1.1");
  assert(client.pos == 25);   // the '\r' is read, the '\n' is left
}

// A line of exactly kMaxLine bytes passes; one byte more is refused, and
// the read stops there instead of taking the rest into memory.
static void testLineTooLong() {
  Clock clock;
  std::string line;
  FakeClient fits{std::string(reqrules::kMaxLine, 'a') + "\r"};
  assert(readOne(fits, line, clock) == reqrules::LineEnd::Found);
  assert(line.size() == reqrules::kMaxLine);
  line.clear();
  FakeClient over{std::string(100000, 'a') + "\r"};
  assert(readOne(over, line, clock) == reqrules::LineEnd::TooLong);
  assert(line.size() == reqrules::kMaxLine);
  assert(over.pos == reqrules::kMaxLine + 1);
}

// A sender that stops: the line ends after the idle time, cut short, as the
// core's own read does.
static void testLineQuiet() {
  FakeClient client{"Host: pan"};
  Clock clock;
  std::string line;
  assert(readOne(client, line, clock) == reqrules::LineEnd::Quiet);
  assert(line == "Host: pan" && clock.ms == 1000);
}

// Headers that take longer than the deadline are refused, even when bytes
// keep coming (one byte per pause would otherwise last 5 s per byte).
static void testLineLate() {
  FakeClient client{"Host: panel\r"};
  client.gapAt = 3;
  Clock clock;
  clock.ms = 1999;
  std::string line;
  assert(readOne(client, line, clock, 2000) == reqrules::LineEnd::Late);
  assert(line == "Hos");
}

// The line cannot grow (no free memory) after 3 bytes: the read says so,
// instead of passing the 3 bytes as a complete line (reviewer's case on
// PR 129).
static void testLineNoMemory() {
  FakeClient client{"Hello\r"};
  Clock clock;
  ShortText line{3, {}};
  const auto end = reqrules::readLine(client, '\r', reqrules::kMaxLine, 1000, 0, line,
                                      [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(end == reqrules::LineEnd::NoMemory);
  assert(line.data == "Hel");
}

// Content-Length: once and plain digits; spaces around the value and any
// letter case of the name are fine.
static void testContentLength() {
  using reqrules::HeadersVerdict;
  assert(reqrules::checkHeaders(headersOf({"Content-Length: 12"}), true, false) ==
         HeadersVerdict::Accept);
  assert(reqrules::checkHeaders(headersOf({"content-length:7  "}), true, false) ==
         HeadersVerdict::Accept);
  assert(reqrules::checkHeaders(headersOf({}), true, false) == HeadersVerdict::Accept);
  for (const char* bad : {"Content-Length: 12abc", "Content-Length: -5",
                          "Content-Length: ", "Content-Length: +3",
                          "Content-Length: 12345678901", "Content-Length: 1 2"}) {
    assert(reqrules::checkHeaders(headersOf({bad}), true, false) == HeadersVerdict::BadLength);
  }
  // Twice, even with the same number: the core would take the last one.
  assert(reqrules::checkHeaders(headersOf({"Content-Length: 5", "Content-Length: 5"}),
                                true, false) == HeadersVerdict::BadLength);
}

// A multipart form only for the firmware upload; other types pass.
static void testMultipart() {
  using reqrules::HeadersVerdict;
  const auto form = headersOf({"Content-Type: multipart/form-data; boundary=x",
                               "Content-Length: 100"});
  assert(reqrules::checkHeaders(form, true, true) == HeadersVerdict::Accept);
  assert(reqrules::checkHeaders(form, true, false) == HeadersVerdict::FormRefused);
  assert(reqrules::checkHeaders(headersOf({"CONTENT-TYPE: Multipart/mixed"}), true, false) ==
         HeadersVerdict::FormRefused);
  assert(reqrules::checkHeaders(headersOf({"Content-Type: application/json"}), true, false) ==
         HeadersVerdict::Accept);
  // Not a Content-Type header, only a value that looks like one.
  assert(reqrules::checkHeaders(headersOf({"X-Note: multipart/form-data"}), true, false) ==
         HeadersVerdict::Accept);
}

// A request without a body (GET, HEAD, OPTIONS) must not announce one: the
// web server reads no body after it, so the bytes would be taken as the
// next request (issue #95). Content-Length 0 and no length at all pass.
static void testNoBodyRequest() {
  using reqrules::HeadersVerdict;
  const auto get = [](std::initializer_list<const char*> lines) {
    return reqrules::checkHeaders(headersOf(lines), false, false);
  };
  assert(get({}) == HeadersVerdict::Accept);
  assert(get({"Content-Length: 0"}) == HeadersVerdict::Accept);
  assert(get({"Content-Length: 000"}) == HeadersVerdict::Accept);
  assert(get({"Content-Length: 5"}) == HeadersVerdict::BodyNotTaken);
  assert(get({"Content-Length: 0010"}) == HeadersVerdict::BodyNotTaken);
  assert(get({"Content-Length: 5abc"}) == HeadersVerdict::BadLength);
  assert(get({"Content-Length: 0", "Content-Length: 0"}) == HeadersVerdict::BadLength);
  assert(get({"Transfer-Encoding: chunked"}) == HeadersVerdict::PiecesNotTaken);
  assert(get({"transfer-encoding:identity", "Content-Length: 0"}) ==
         HeadersVerdict::PiecesNotTaken);
  // A form type alone announces no body: a browser may send it on a GET.
  assert(get({"Content-Type: multipart/form-data; boundary=x"}) == HeadersVerdict::Accept);
  // With a body, the length and the pieces are judged later (PortalBodyLimit.h).
  assert(reqrules::checkHeaders(headersOf({"Content-Length: 5"}), true, false) ==
         HeadersVerdict::Accept);
  assert(reqrules::checkHeaders(headersOf({"Transfer-Encoding: chunked"}), true, false) ==
         HeadersVerdict::Accept);
}

// Header lines are counted; the count stops at 255 instead of wrapping.
static void testCount() {
  reqrules::Headers h;
  for (int i = 0; i < 300; ++i) reqrules::addHeader(h, "X-A: 1", 6);
  assert(h.count == 255 && h.count > reqrules::kMaxHeaders);
}

int main() {
  testLineFound();
  testLineTooLong();
  testLineQuiet();
  testLineLate();
  testLineNoMemory();
  testContentLength();
  testMultipart();
  testNoBodyRequest();
  testCount();
  std::puts("test_request_rules: OK");
  return 0;
}
