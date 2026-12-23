// Host test of RequestIntake.h: a request to the ESP8266 web page is taken
// in piece by piece and feed() never waits for the client (issue #95: a
// slow body kept the panel reading, an alert check was 2,648 ms late on an
// Ultra).
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
// Exercise the optional diagnostic as part of the regular host suite.
// A separate build with -DUSP_MINI_PORTAL_DIAG=0 covers the release path.
#ifndef USP_MINI_PORTAL_DIAG
#define USP_MINI_PORTAL_DIAG 1
#endif
#include "RequestIntake.h"
#include <cassert>
#include <cstdio>
#include <deque>
#include <functional>
#include <initializer_list>
#include <string>

namespace {

using intake::Intake;
using intake::Step;
using portalbody::Verdict;

// A connection whose bytes arrive in pieces, like network packets: only
// the first piece can be looked at, as on the panel.
struct FakeClient {
  std::deque<std::string> pieces;
  size_t peeks = 0;   // how often the test asked for bytes
  void arrive(const std::string& bytes) { pieces.push_back(bytes); }
  size_t peekAvailable() {
    ++peeks;
    return pieces.empty() ? 0 : pieces.front().size();
  }
  const char* peekBuffer() { return pieces.front().data(); }
  void peekConsume(size_t count) {
    pieces.front().erase(0, count);
    if (pieces.front().empty()) pieces.pop_front();
  }
  // All bytes that have arrived and were not taken.
  std::string left() const {
    std::string all;
    for (const std::string& piece : pieces) all += piece;
    return all;
  }
};

constexpr uint32_t kMaxBody = 8192;   // the settings limit of the web page

// Every address takes the settings limit: for the tests that are not about
// the limits of the addresses.
uint32_t anyAddress(const reqrules::Target&) { return kMaxBody; }

// Plenty of free memory.
portalbody::Room plenty() { return {100000, 100000}; }

Step feed(Intake& in, FakeClient& client, uint32_t now) {
  return in.feed(client, now, anyAddress, plenty);
}

// The request line and the headers as the web server will read them.
std::string headOf(Intake& in) {
  std::string head;
  for (int c = in.readHeadByte(); c >= 0; c = in.readHeadByte()) head += char(c);
  return head;
}

// The body kept in memory ("" when none is kept).
std::string bodyOf(const Intake& in) {
  const uint8_t* data = nullptr;
  size_t len = 0;
  if (!in.body(data, len)) return "";
  return std::string(reinterpret_cast<const char*>(data), len);
}

const char kGet[] = "GET /api/status HTTP/1.1\r\nHost: panel\r\n\r\n";
const char kPostHead[] =
    "POST /api/notify HTTP/1.1\r\nHost: panel\r\nContent-Length: 10\r\n\r\n";

}  // namespace

// Nothing has arrived: feed() says Wait and no request has started.
static void testNothingYet() {
  Intake in;
  FakeClient client;
  assert(feed(in, client, 0) == Step::Wait);
  assert(!in.started());
}

// A request without a body in one packet is ready at once, byte for byte.
static void testGetInOnePiece() {
  Intake in;
  FakeClient client;
  client.arrive(kGet);
  assert(feed(in, client, 5) == Step::Ready);
  assert(headOf(in) == kGet);
  assert(bodyOf(in).empty());
  assert(client.left().empty());
}

// Headers and body arrive byte by byte: every feed() returns without a
// wait, and the request is ready when the last byte is in.
static void testByteByByte() {
  Intake in;
  FakeClient client;
  const std::string all = std::string(kPostHead) + "text=hello";
  for (size_t i = 0; i < all.size(); ++i) {
    client.arrive(all.substr(i, 1));
    const Step step = feed(in, client, uint32_t(i));
    assert(step == (i + 1 == all.size() ? Step::Ready : Step::Wait));
  }
  assert(headOf(in) == kPostHead);
  assert(bodyOf(in) == "text=hello");
}

// feed() looks at the connection a bounded number of times even when the
// client has sent nothing more: it cannot keep the panel busy.
static void testNeverSpins() {
  Intake in;
  FakeClient client;
  client.arrive("POST /api/notify HTTP/1.1\r\nHost:");
  assert(feed(in, client, 0) == Step::Wait);
  assert(client.peeks == 2);   // the piece, then "nothing more"
}

// Only the body the headers announce is taken: what follows it (the next
// request on the same connection) stays on the connection.
static void testStopsAfterBody() {
  Intake in;
  FakeClient client;
  client.arrive(std::string(kPostHead) + "text=hello" + kGet);
  assert(feed(in, client, 0) == Step::Ready);
  assert(bodyOf(in) == "text=hello");
  assert(client.left() == kGet);
  in.release();   // the next request is taken in the same way
  assert(feed(in, client, 1) == Step::Ready);
  assert(headOf(in) == kGet);
}

// The firmware upload is a multipart form: only its headers are taken, the
// web server reads the image from the connection in small pieces.
static void testUploadIsNotKept() {
  Intake in;
  FakeClient client;
  const std::string head =
      "POST /update HTTP/1.1\r\nContent-Type: multipart/form-data; boundary=x\r\n"
      "Content-Length: 900000\r\n\r\n";
  client.arrive(head + "--x\r\nimage bytes");
  assert(feed(in, client, 0) == Step::Ready);
  assert(headOf(in) == head);
  assert(bodyOf(in).empty());
  assert(client.left() == "--x\r\nimage bytes");
}

// A body over the limit, a Content-Length sent twice and one that is not a
// number are not kept: the web page refuses them without reading them.
static void testBodyThatIsNotKept() {
  const char* heads[] = {
      "POST /api/config HTTP/1.1\r\nContent-Length: 8193\r\n\r\n",
      "POST /api/config HTTP/1.1\r\nContent-Length: 4\r\nContent-Length: 4\r\n\r\n",
      "POST /api/config HTTP/1.1\r\nContent-Length: 5abc\r\n\r\n",
      "POST /api/config HTTP/1.1\r\nContent-Length: 99999999999\r\n\r\n",
  };
  for (const char* head : heads) {
    Intake in;
    FakeClient client;
    client.arrive(std::string(head) + "body");
    assert(feed(in, client, 0) == Step::Ready);
    assert(bodyOf(in).empty());
    assert(client.left() == "body");
  }
}

// No free memory at all.
static portalbody::Room noRoom() { return {0, 0}; }

// The web server reads no body after GET, HEAD and OPTIONS (and takes any
// method word it does not know for a GET). Whatever such a request says
// about a body, it is ready as soon as its headers are in: no memory is
// taken and no body is waited for, so the web page can refuse it at once
// (reviewer's case on PR 142: before, a GET with Content-Length 5 waited
// for 5 bytes and got 408, or 503 with no free memory, instead of 413).
static void testNoBodyMethodsAreReadyAfterHead() {
  for (const char* method : {"GET", "HEAD", "OPTIONS", "BREW", "post"}) {
    for (const char* length : {"5", "0", "8192", "5abc"}) {
      Intake in;
      FakeClient client;
      const std::string head = std::string(method) + " /api/status HTTP/1.1\r\n" +
                               "Content-Length: " + length + "\r\n\r\n";
      client.arrive(head);   // the headers only: no byte of a body yet
      assert(in.feed(client, 0, anyAddress, noRoom) == Step::Ready);
      assert(in.arrivingBody() == 0 && bodyOf(in).empty());
      assert(headOf(in) == head);
      client.arrive("hello");   // a body sent later is left on the connection
      assert(in.feed(client, 1, anyAddress, noRoom) == Step::Ready);
      assert(client.left() == "hello");
    }
  }
}

// The receive limits of the web page by address, as kRoutes in
// src/WebPortal.cpp has them (buttons 64, screen 128, message 512,
// settings 8192); `asked` counts how often the intake asked.
struct Addresses {
  int asked = 0;
  uint32_t operator()(const reqrules::Target& target) {
    ++asked;
    if (std::string(target.method, target.methodLen) != "POST") return 0;
    const std::string path(target.path, target.pathLen);
    if (path == "/api/reboot") return 64;
    if (path == "/api/screen") return 128;
    if (path == "/api/notify") return 512;
    if (path == "/api/config") return 8192;
    return 0;
  }
};

// The head of a POST to `path` that announces `length` bytes.
static std::string postHead(const std::string& path, uint32_t length) {
  return "POST " + path + " HTTP/1.1\r\nContent-Length: " + std::to_string(length) +
         "\r\n\r\n";
}

// Issue #79: a body longer than the limit of its own address gets no
// memory and is not waited for, even when it is far below the 8 KB the
// settings take. Before, every address kept up to 8 KB while it arrived and
// the limit of the address was only looked at afterwards. Checked one byte
// over each limit, with the headers only and with no free memory: the
// request is handed on at once (the page then answers 413).
static void testOverTheAddressLimitIsNotKept() {
  const std::pair<const char*, uint32_t> limits[] = {
      {"/api/reboot", 64}, {"/api/screen", 128}, {"/api/notify", 512},
      {"/api/config", 8192}, {"/api/unknown", 0}, {"/api/notify?x=1", 512}};
  for (const auto& [path, limit] : limits) {
    Intake in;
    FakeClient client;
    Addresses addresses;
    client.arrive(postHead(path, limit + 1));   // no byte of the body yet
    assert(in.feed(client, 0, std::ref(addresses), noRoom) == Step::Ready);
    assert(addresses.asked == 1);
    assert(in.arrivingBody() == 0 && bodyOf(in).empty());
    client.arrive("body");
    assert(in.feed(client, 1, std::ref(addresses), noRoom) == Step::Ready);
    assert(client.left() == "body");   // nothing of the body was taken
  }
}

// A body of exactly the limit of its address is kept, as before; and with
// no free memory it is still refused with 503, not handed on.
static void testAtTheAddressLimitIsKept() {
  const std::pair<const char*, uint32_t> limits[] = {
      {"/api/reboot", 64}, {"/api/screen", 128}, {"/api/notify", 512}, {"/api/config", 8192}};
  for (const auto& [path, limit] : limits) {
    Intake in;
    FakeClient client;
    Addresses addresses;
    client.arrive(postHead(path, limit));
    assert(in.feed(client, 0, std::ref(addresses), plenty) == Step::Wait);
    assert(in.arrivingBody() == limit);
    client.arrive(std::string(limit, 'x'));
    assert(in.feed(client, 1, std::ref(addresses), plenty) == Step::Ready);
    assert(bodyOf(in).size() == limit);

    Intake full;
    FakeClient other;
    other.arrive(postHead(path, limit));
    assert(full.feed(other, 0, std::ref(addresses), noRoom) == Step::Refused);
    assert(full.refusal() == Verdict::NoMemory);
  }
}

// A request without a body never asks for a limit; a request line the web
// server cannot read (no second space) takes no body either.
static void testLimitIsAskedOnlyForABody() {
  Addresses addresses;
  Intake get;
  FakeClient client;
  client.arrive("GET /api/config HTTP/1.1\r\nContent-Length: 5\r\n\r\n");
  assert(get.feed(client, 0, std::ref(addresses), plenty) == Step::Ready);
  Intake none;
  FakeClient plain;
  plain.arrive("POST /api/config HTTP/1.1\r\n\r\n");
  assert(none.feed(plain, 0, std::ref(addresses), plenty) == Step::Ready);
  assert(addresses.asked == 0);
  Intake odd;
  FakeClient broken;
  broken.arrive("POST /api/config\r\nContent-Length: 5\r\n\r\n");
  assert(odd.feed(broken, 0, std::ref(addresses), plenty) == Step::Ready);
  assert(addresses.asked == 0 && bodyOf(odd).empty());
}

// The method word and the address of a request line, as the core cuts them.
static void testSplitRequestLine() {
  reqrules::Target t;
  const std::string line = "POST /api/notify?sec=5&x=a%20b HTTP/1.1";
  assert(reqrules::splitRequestLine(line.data(), line.size(), t));
  assert(std::string(t.method, t.methodLen) == "POST");
  assert(std::string(t.path, t.pathLen) == "/api/notify");
  const std::string root = "GET / HTTP/1.1";
  assert(reqrules::splitRequestLine(root.data(), root.size(), t));
  assert(std::string(t.path, t.pathLen) == "/");
  for (const std::string bad : {"", "POST", "POST /api/notify", "POST "}) {
    assert(!reqrules::splitRequestLine(bad.data(), bad.size(), t));
  }
}

// The four methods with a body are told by their exact word.
static void testMethodTakesBody() {
  for (const char* yes : {"POST /a HTTP/1.1", "PUT /a HTTP/1.1", "PATCH /a HTTP/1.1",
                          "DELETE /a HTTP/1.1", "POST"}) {
    assert(reqrules::methodTakesBody(yes, strlen(yes)));
  }
  for (const char* no : {"GET /a HTTP/1.1", "HEAD /a HTTP/1.1", "OPTIONS /a HTTP/1.1",
                         "post /a HTTP/1.1", "POSTS /a HTTP/1.1", "POS /a HTTP/1.1",
                         "", " POST /a HTTP/1.1"}) {
    assert(!reqrules::methodTakesBody(no, strlen(no)));
  }
}

// The earlier refusals still come first for a request without a body:
// headers over 4 KB get 431 and slow headers get 408, before any length
// is looked at. A POST still waits for its body.
static void testNoBodyMethodKeepsEarlierRefusals() {
  Intake large;
  FakeClient client;
  client.arrive("GET /api/status HTTP/1.1\r\nContent-Length: 5\r\nX-Pad: " +
                std::string(intake::kMaxHeadBytes, 'a') + "\r\n\r\n");
  assert(feed(large, client, 0) == Step::Refused);
  assert(large.refusal() == Verdict::HeadersTooLarge);

  Intake slow;
  FakeClient slowClient;
  slowClient.arrive("GET /api/status HTTP/1.1\r\nContent-Length: 5\r\n");
  assert(feed(slow, slowClient, 0) == Step::Wait);
  Step step = Step::Wait;
  for (uint32_t now = 50; step == Step::Wait && now < 10000; now += 50) {
    step = feed(slow, slowClient, now);
  }
  assert(step == Step::Refused && slow.refusal() == Verdict::SlowRequest);

  Intake post;
  FakeClient postClient;
  postClient.arrive(kPostHead);
  assert(feed(post, postClient, 0) == Step::Wait);
  assert(post.arrivingBody() == 10);
}

// The largest body the page takes is kept whole.
static void testLargestBody() {
  Intake in;
  FakeClient client;
  client.arrive("POST /api/config HTTP/1.1\r\ncontent-length:  8192 \r\n\r\n");
  for (int i = 0; i < 16; ++i) client.arrive(std::string(512, char('a' + i)));
  assert(feed(in, client, 0) == Step::Ready);
  const std::string body = bodyOf(in);
  assert(body.size() == 8192 && body[0] == 'a' && body[8191] == 'p');
}

// The headers end as the web server of the core ends them: at a line
// without a colon too, and a line is the text before its first '\r'.
static void testHeadEndsAsTheCoreDoes() {
  Intake in;
  FakeClient client;
  const std::string head = "POST /x HTTP/1.1\r\nContent-Length: 2\r\nno colon here\r\n";
  client.arrive(head + "okrest");
  assert(feed(in, client, 0) == Step::Ready);
  assert(headOf(in) == head);
  assert(bodyOf(in) == "ok");
  assert(client.left() == "rest");
}

// More than kMaxHeadBytes of headers: refused with 431, and no more than
// that was copied into memory.
static void testHeadTooLarge() {
  Intake in;
  FakeClient client;
  client.arrive("GET / HTTP/1.1\r\n");
  for (int i = 0; i < 10; ++i) client.arrive("X-Filler: " + std::string(500, 'f') + "\r\n");
  assert(feed(in, client, 0) == Step::Refused);
  assert(in.refusal() == Verdict::HeadersTooLarge);
  assert(headOf(in).size() == intake::kMaxHeadBytes);
}

// Headers that take longer than kHeaderMs: 408, on the first feed() after
// the limit, however regularly the bytes keep coming.
static void testSlowHead() {
  Intake in;
  FakeClient client;
  const std::string head = kGet;
  uint32_t now = 0;
  Step step = Step::Wait;
  for (size_t i = 0; i < head.size() && step == Step::Wait; ++i, now += 90) {
    client.arrive(head.substr(i, 1));
    step = feed(in, client, now);
  }
  assert(step == Step::Refused && in.refusal() == Verdict::SlowRequest);
  assert(now - 90 >= reqrules::kHeaderMs && now - 90 < reqrules::kHeaderMs + 90);
}

// The case of the Ultra run: a body of 8 bytes, one a second. It is
// refused when the whole body has taken kBodyTotalMs, and every feed()
// before that returned at once.
static void testSlowBody() {
  Intake in;
  FakeClient client;
  client.arrive("POST /api/notify HTTP/1.1\r\nContent-Length: 8\r\n\r\n");
  assert(feed(in, client, 0) == Step::Wait);
  Step step = Step::Wait;
  uint32_t now = 0;
  for (; step == Step::Wait; now += 50) {
    if (now % 1000 == 0) client.arrive("x");
    step = feed(in, client, now);
  }
  assert(step == Step::Refused && in.refusal() == Verdict::SlowRequest);
  assert(now - 50 == intake::kBodyTotalMs);
}

// Feeds the head of a message at 0 ms, nothing until `lastMs`, and then
// the last piece of its body. Returns what that last feed() said.
static Step lastBodyPieceAt(uint32_t lastMs) {
  Intake in;
  FakeClient client;
  client.arrive(std::string(kPostHead) + "text=");
  const uint32_t quiet = lastMs < intake::kBodyTotalMs ? lastMs : intake::kBodyTotalMs;
  for (uint32_t now = 0; now < quiet; now += 100) assert(feed(in, client, now) == Step::Wait);
  client.arrive("hello");
  const Step step = feed(in, client, lastMs);
  if (step == Step::Refused) {
    assert(in.refusal() == Verdict::SlowRequest);
    assert(client.left() == "hello");   // the late piece was not taken
  }
  return step;
}

// The limit of the body is exact: the last piece 1 ms before it completes
// the request, the last piece at the limit or after it gets 408.
static void testBodyLimitIsExact() {
  assert(lastBodyPieceAt(intake::kBodyTotalMs - 1) == Step::Ready);
  assert(lastBodyPieceAt(intake::kBodyTotalMs) == Step::Refused);
  assert(lastBodyPieceAt(intake::kBodyTotalMs + 40) == Step::Refused);
}

// As lastBodyPieceAt(), for the last piece of the headers of `request`.
static Step lastHeadPieceAt(uint32_t lastMs, const std::string& request) {
  Intake in;
  FakeClient client;
  client.arrive(request.substr(0, 10));
  const uint32_t quiet = lastMs < reqrules::kHeaderMs ? lastMs : reqrules::kHeaderMs;
  for (uint32_t now = 0; now < quiet; now += 100) assert(feed(in, client, now) == Step::Wait);
  client.arrive(request.substr(10));
  const Step step = feed(in, client, lastMs);
  if (step == Step::Refused) assert(in.refusal() == Verdict::SlowRequest);
  return step;
}

// The limit of the headers is exact too, for a request without a body and
// for one whose body comes in the same piece: late headers cannot slip
// through by starting the body.
static void testHeadLimitIsExact() {
  const std::string post = std::string(kPostHead) + "text=hello";
  for (const std::string& request : {std::string(kGet), post}) {
    assert(lastHeadPieceAt(reqrules::kHeaderMs - 1, request) == Step::Ready);
    assert(lastHeadPieceAt(reqrules::kHeaderMs, request) == Step::Refused);
    assert(lastHeadPieceAt(reqrules::kHeaderMs + 40, request) == Step::Refused);
  }
}

// The body has its own full time after headers that came just in time.
static void testBodyClockStartsAfterHead() {
  Intake in;
  FakeClient client;
  const std::string head = kPostHead;
  client.arrive(head.substr(0, 10));
  const uint32_t headEnd = reqrules::kHeaderMs - 1;
  uint32_t now = 0;
  for (; now < headEnd; now += 100) assert(feed(in, client, now) == Step::Wait);
  client.arrive(head.substr(10));
  assert(feed(in, client, headEnd) == Step::Wait);   // headers in, body awaited
  for (now = headEnd + 50; now < headEnd + intake::kBodyTotalMs; now += 100) {
    assert(feed(in, client, now) == Step::Wait);
  }
  client.arrive("text=hello");
  assert(feed(in, client, headEnd + intake::kBodyTotalMs) == Step::Refused);
  assert(in.refusal() == Verdict::SlowRequest);
}

// The panel was busy for 4 s between two rounds (a secure request): that
// time is not counted against the client, whose body was waiting.
static void testBusyPanelIsNotTheClientsFault() {
  Intake in;
  FakeClient client;
  client.arrive(std::string(kPostHead) + "text=");
  assert(feed(in, client, 0) == Step::Wait);
  assert(feed(in, client, 4000) == Step::Wait);   // nothing new, not refused
  client.arrive("hello");
  assert(feed(in, client, 4050) == Step::Ready);
}

// A main loop that is always slow (a round every 500 ms) does not switch
// the limit off: every pause still counts as kAwayMs.
static void testSlowLoopStillHasALimit() {
  Intake in;
  FakeClient client;
  client.arrive(kPostHead);
  Step step = Step::Wait;
  uint32_t rounds = 0;
  for (; step == Step::Wait; ++rounds) step = feed(in, client, rounds * 500);
  assert(in.refusal() == Verdict::SlowRequest);
  assert(rounds - 1 == intake::kBodyTotalMs / intake::kAwayMs);
}

// arrivingBody() names a body only while its memory is held and the
// request is not complete: that is what gives way to an alert check.
static void testArrivingBody() {
  Intake in;
  FakeClient client;
  assert(in.arrivingBody() == 0);
  client.arrive("POST /api/config HTTP/1.1\r\nContent-Length: 5000\r\n");
  assert(feed(in, client, 0) == Step::Wait && in.arrivingBody() == 0);
  client.arrive("\r\n" + std::string(4000, 'a'));
  assert(feed(in, client, 1) == Step::Wait && in.arrivingBody() == 5000);
  client.arrive(std::string(1000, 'b'));
  assert(feed(in, client, 2) == Step::Ready && in.arrivingBody() == 0);
  in.release();
  assert(in.arrivingBody() == 0);
}

// Not enough free memory for the body: 503 before any of it is taken, by
// the same rule as before (PortalBodyLimit.h: twice the body and a spare).
static void testNoRoomForBody() {
  Intake in;
  FakeClient client;
  client.arrive("POST /api/config HTTP/1.1\r\nContent-Length: 8192\r\n\r\nbody");
  const Step step = in.feed(client, 0, anyAddress, [] { return portalbody::Room{20000, 9000}; });
  assert(step == Step::Refused && in.refusal() == Verdict::NoMemory);
  assert(client.left() == "body");
}

// The clock works across the wrap of millis() (49.7 days).
static void testClockWrap() {
  Intake in;
  FakeClient client;
  client.arrive(kPostHead);
  const uint32_t start = 0xFFFFFF00u;
  assert(feed(in, client, start) == Step::Wait);
  Step step = Step::Wait;
  uint32_t passed = 0;
  for (; step == Step::Wait; passed += 50) step = feed(in, client, start + passed);
  assert(in.refusal() == Verdict::SlowRequest && passed - 50 == intake::kBodyTotalMs);
}

// After an answer the connection is closed at once only when the client
// did not ask to keep it and has sent nothing more (issue #131).
static void testCloseAfterAnswer() {
  assert(intake::closeAfterAnswer(false, false));
  assert(!intake::closeAfterAnswer(true, false));    // keep-alive: wait for more
  assert(!intake::closeAfterAnswer(false, true));    // more bytes: read them first
  assert(!intake::closeAfterAnswer(true, true));
}

// A read request of a client that has already closed its side is not
// answered: the answer cannot be written and trying costs the panel one
// second (issue #307). A request that changes something is carried out.
static void testWorthAnswering() {
  assert(intake::worthAnswering(false, false));   // GET, the client waits
  assert(intake::worthAnswering(false, true));    // POST, the client waits
  assert(!intake::worthAnswering(true, false));   // GET, the client gave up
  assert(intake::worthAnswering(true, true));     // POST is carried out anyway
}

// The intake says which kind of request it holds, so that the rule above
// can be asked as soon as the request is complete.
static void testIntakeKnowsTheKindOfRequest() {
  for (const char* method : {"GET", "HEAD", "OPTIONS"}) {
    Intake in;
    FakeClient client;
    client.arrive(std::string(method) + " /api/status HTTP/1.1\r\n\r\n");
    assert(feed(in, client, 0) == Step::Ready);
    assert(!in.takesBody());
    assert(!intake::worthAnswering(true, in.takesBody()));
  }
  for (const char* method : {"POST", "PUT", "PATCH", "DELETE"}) {
    Intake in;
    FakeClient client;
    client.arrive(std::string(method) + " /api/reboot HTTP/1.1\r\n\r\n");
    assert(feed(in, client, 0) == Step::Ready);
    assert(in.takesBody());
    assert(intake::worthAnswering(true, in.takesBody()));
  }
  // release() forgets the kind: the next request starts clean.
  Intake in;
  FakeClient client;
  client.arrive("POST /api/reboot HTTP/1.1\r\n\r\n");
  assert(feed(in, client, 0) == Step::Ready && in.takesBody());
  in.release();
  assert(!in.takesBody());
}

#if USP_MINI_PORTAL_DIAG
// #141: a 2.5 s client pause can complete because one 900 ms feed gap
// contributes only 100 ms to the header deadline.
static void testHeaderDiagnostic() {
  Intake in;
  FakeClient client;
  client.arrive("GET /api/status HTTP/1.1\r\n");
  assert(feed(in, client, 0) == Step::Wait);
  assert(feed(in, client, 100) == Step::Wait);
  assert(feed(in, client, 1000) == Step::Wait);
  for (uint32_t now = 1100; now < 2500; now += 100)
    assert(feed(in, client, now) == Step::Wait);
  client.arrive("\r\n");
  assert(feed(in, client, 2500) == Step::Ready);
  const auto timing = in.headerTiming();
  assert(timing.elapsedMs == 2500 && timing.discountedMs == 800);
  assert(timing.elapsedMs - timing.discountedMs < reqrules::kHeaderMs);
  in.release();
  assert(in.headerTiming().elapsedMs == 0 && in.headerTiming().discountedMs == 0);
  client.arrive("GET / HTTP/1.1\r\n");
  assert(feed(in, client, 3000) == Step::Wait);
  for (uint32_t now = 3100; now < 3000 + reqrules::kHeaderMs; now += 100)
    assert(feed(in, client, now) == Step::Wait);
  assert(feed(in, client, 3000 + reqrules::kHeaderMs) == Step::Refused);
  assert(in.refusal() == Verdict::SlowRequest);
  assert(in.headerTiming().elapsedMs == reqrules::kHeaderMs);
  assert(in.headerTiming().discountedMs == 0);
}

// Header time must cross millis() wrap and not include body time.
static void testHeaderDiagnosticWrapAndBody() {
  Intake in;
  FakeClient client;
  const uint32_t start = 0xFFFFFF00u;
  client.arrive("POST /api/config HTTP/1.1\r\n");
  assert(feed(in, client, start) == Step::Wait);
  client.arrive("Content-Length: 10\r\n\r\n");
  assert(feed(in, client, start + 500) == Step::Wait);
  assert(in.headerTiming().elapsedMs == 500);
  assert(in.headerTiming().discountedMs == 400);
  assert(in.declaredBodyBytes() == 10);
  client.arrive("text=hello");
  assert(feed(in, client, start + 1500) == Step::Ready);
  assert(in.headerTiming().elapsedMs == 500);
  assert(in.headerTiming().discountedMs == 400);
  in.release();
  assert(in.declaredBodyBytes() == 0);
}

static void testDiagnosticRefusedBodyLength() {
  Intake in;
  FakeClient client;
  client.arrive("POST /api/config HTTP/1.1\r\nContent-Length: 8192\r\n\r\n");
  const Step step = in.feed(client, 0, anyAddress, [] { return portalbody::Room{20000, 9000}; });
  assert(step == Step::Refused && in.refusal() == Verdict::NoMemory);
  assert(in.declaredBodyBytes() == 8192);
  in.release();
  client.arrive("POST /api/config HTTP/1.1\r\nContent-Length: 8\r\nContent-Length: 8\r\n\r\n");
  assert(feed(in, client, 1) == Step::Ready);
  assert(in.declaredBodyBytes() == 0);
}
#endif

int main() {
  testCloseAfterAnswer();
  testNothingYet();
  testGetInOnePiece();
  testByteByByte();
  testNeverSpins();
  testStopsAfterBody();
  testUploadIsNotKept();
  testBodyThatIsNotKept();
  testNoBodyMethodsAreReadyAfterHead();
  testMethodTakesBody();
  testOverTheAddressLimitIsNotKept();
  testAtTheAddressLimitIsKept();
  testLimitIsAskedOnlyForABody();
  testSplitRequestLine();
  testNoBodyMethodKeepsEarlierRefusals();
  testLargestBody();
  testHeadEndsAsTheCoreDoes();
  testHeadTooLarge();
  testSlowHead();
  testSlowBody();
  testBodyLimitIsExact();
  testHeadLimitIsExact();
  testBodyClockStartsAfterHead();
  testBusyPanelIsNotTheClientsFault();
  testSlowLoopStillHasALimit();
  testArrivingBody();
  testNoRoomForBody();
  testClockWrap();
  testWorthAnswering();
  testIntakeKnowsTheKindOfRequest();
#if USP_MINI_PORTAL_DIAG
  testHeaderDiagnostic();
  testHeaderDiagnosticWrapAndBody();
  testDiagnosticRefusedBodyLength();
#endif
  std::puts("test_request_intake: OK");
  return 0;
}
