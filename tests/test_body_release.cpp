// Host test of BodyRelease.h: the web page frees the text of a request body
// once it has read it, instead of leaving it in memory until the next
// request (issue #131: 8 KB of settings kept the next alert check from
// starting, "TLS heap before trust").
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "BodyRelease.h"
#include <cassert>
#include <cstdio>
#include <string>

namespace {

// A text that counts how many of its kind hold memory, like String.
int g_buffers = 0;

struct Text {
  std::string data;
  Text() = default;
  explicit Text(size_t size) : data(size, 'x') { ++g_buffers; }
  Text& operator=(Text&& other) noexcept {
    if (!data.empty()) --g_buffers;   // the old buffer is freed
    data = std::move(other.data);
    other.data.clear();
    return *this;
  }
  ~Text() {
    if (!data.empty()) --g_buffers;
  }
};

// One argument of a request, as the core keeps it.
struct Arg {
  Text key;
  Text value;
};

}  // namespace

// The "plain" argument after the others is emptied and its memory freed;
// the address line arguments stay as they were.
static void testFreesPlain() {
  Arg args[3];
  args[0].value = Text(10);
  args[1].value = Text(20);
  args[2].value = Text(8192);   // "plain": the body
  assert(g_buffers == 3);
  bodyrelease::releasePlain(args, 2, 1);
  assert(args[2].value.data.empty());
  assert(g_buffers == 2);
  assert(args[0].value.data.size() == 10 && args[1].value.data.size() == 20);
}

// The core's query argument lookup would return the first named "plain".
// Selecting by the core's body slot must never read or release that text.
static void testSelectActualBody() {
  struct RequestArg { std::string key, value; };
  RequestArg args[] = {{"plain", "query"}, {"other", "value"}, {"plain", "body"}};
  const RequestArg* readOnly = args;
  const auto* body = bodyrelease::plainArgument(readOnly, 2, 1);
  assert(body == &args[2] && body->value == "body");
  bodyrelease::releasePlain(args, 2, 1);
  assert(args[0].value == "query" && args[1].value == "value");
  assert(body->value.empty());
  // An empty actual body is still distinguishable from a missing body.
  assert(bodyrelease::plainArgument(readOnly, 2, 1) == &args[2]);
  assert(bodyrelease::plainArgument(readOnly, 2, 0) == nullptr);
  assert(bodyrelease::plainArgument(readOnly, 2, 2) == nullptr);
  assert(bodyrelease::plainArgument(readOnly, -1, 1) == nullptr);
  assert(bodyrelease::plainArgument<RequestArg>(nullptr, 0, 1) == nullptr);
}

// A request without a body has no "plain": nothing is touched.
static void testNoPlain() {
  Arg args[2];
  args[0].value = Text(10);
  args[1].value = Text(5);   // the spare slot, not a body
  bodyrelease::releasePlain(args, 1, 0);
  assert(args[1].value.data.size() == 5);
}

// No arguments at all (before the first request), or a bad count: no crash.
static void testNothingToFree() {
  bodyrelease::releasePlain<Arg>(nullptr, 0, 1);
  Arg args[1];
  args[0].value = Text(4);
  bodyrelease::releasePlain(args, -1, 1);
  assert(args[0].value.data.size() == 4);
}

// A second release finds an empty text and changes nothing.
static void testTwice() {
  Arg args[1];
  args[0].value = Text(100);
  bodyrelease::releasePlain(args, 0, 1);
  const int left = g_buffers;
  bodyrelease::releasePlain(args, 0, 1);
  assert(args[0].value.data.empty() && g_buffers == left);
}

// A server that counts how often the page freed its body.
struct FakeServer {
  int released = 0;
  void releaseBody() { ++released; }
};

// A function shaped like readSettingsBody(): it answers early on a bad
// body, and the body must be freed on that way out too.
static int handler(FakeServer& server, bool bodyOk) {
  bodyrelease::ReleaseOnExit<FakeServer> release(server);
  if (!bodyOk) return 400;   // early answer: the body must still be freed
  return 200;
}

// The body is freed once on the early answer and once on the normal one,
// and the answer itself stays as it was.
static void testReleaseOnExit() {
  FakeServer server;
  assert(handler(server, false) == 400);
  assert(server.released == 1);
  assert(handler(server, true) == 200);
  assert(server.released == 2);
  {
    bodyrelease::ReleaseOnExit<FakeServer> release(server);
    release.now();
    assert(server.released == 3);
    release.now();
  }
  assert(server.released == 3);
}

int main() {
  testReleaseOnExit();
  testFreesPlain();
  testSelectActualBody();
  testNoPlain();
  testNothingToFree();
  testTwice();
  std::puts("test_body_release: all passed");
  return 0;
}
