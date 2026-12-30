// How often the loader asks GitHub when an answer is lost or wrong: the
// real requests (src/loader/LoaderFetch.h) and tries (LoaderRetry.h) with
// a pretend HTTP client and clock.
//
// Build: g++ -std=c++17 -I src -I <ArduinoJson> tests/test_loader_fetch.cpp
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "loader/LoaderFetch.h"
#include "loader/LoaderRetry.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The only memory that the loader asks for with new (std::nothrow).
static bool gNoMemory = false;
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return gNoMemory ? nullptr : std::malloc(size);
}
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

static uint32_t gNow = 0;
static uint32_t now() { return gNow; }
static void idle() { ++gNow; }

// One answer of the server: `size` is the promised length.
struct Answer {
  int status;
  int size;
  std::string body;   // what arrives before the connection ends
};

static Answer whole(const std::string& body) { return {200, int(body.size()), body}; }

struct Tls {};

// Stands in for HTTPClient and its connection.
struct Http {
  Answer answer;
  size_t given = 0;
  void setTimeout(uint32_t) {}
  void useHTTP10(bool) {}
  bool begin(Tls&, const char*) { return true; }
  int GET() { return answer.status; }
  int getSize() { return answer.size; }
  Http& getStream() { return *this; }
  void end() {}
  int available() { return int(answer.body.size() - given); }
  bool connected() { return available() > 0; }
  int read(uint8_t* out, size_t want) {
    const size_t n = std::min(want, answer.body.size() - given);
    std::memcpy(out, answer.body.data() + given, n);
    given += n;
    return int(n);
  }
};

struct Result {
  int tries;
  std::string code;   // of the last try, "" when it worked
};

// Try with these answers, the last one again and again.
template <typename Ask>
static Result run(const std::vector<Answer>& answers, Ask ask) {
  Result result{0, ""};
  loader::runTries(
      [&](bool first) {
        check("only the first try is called the first", first == (result.tries == 0));
        Http http{answers[std::min(size_t(result.tries), answers.size() - 1)]};
        ++result.tries;
        const char* code = ask(http);
        result.code = code ? code : "";
        return code;
      },
      [&](int number) { check("the next try is announced", number == result.tries + 1); });
  return result;
}

static std::string listWith(const std::string& size) {
  return "{\"version\":\"0.6.2\",\"files\":{\"esp8266\":{\"name\":\"usp-mini-0.6.2-shelly.bin\",\"size\":" + size +
         ",\"sha256\":\"" + std::string(64, 'a') + "\"}}}";
}

static Result list(const std::vector<Answer>& answers) {
  return run(answers, [](Http& http) {
    Tls tls;
    loader::Release release{};
    return loader::fetchList(http, tls, 5000, release, now, idle);
  });
}

// The file of a release with 1000 bytes. `refused`: the panel stops it.
static Result file(const std::vector<Answer>& answers, bool refused = false) {
  return run(answers, [refused](Http& http) {
    Tls tls;
    loader::Release release{};
    release.size = 1000;
    size_t got = 0;
    const char* code = loader::fetchFile(
        http, tls, release, [&](uint8_t*, size_t n) { got += n; return !refused; }, now, idle);
    if (refused) return "crc";   // installFail() keeps the first reason
    check("a good file came whole", code || got == 1000);
    return code;
  });
}

static bool is(const Result& result, int tries, const char* code) {
  return result.tries == tries && result.code == code;
}

int main() {
  const std::string good = listWith("1000"), bytes(1000, 'x');
  const Answer lost{-1, -1, ""}, cutList{200, int(good.size()), good.substr(0, 50)};

  check("list: at once", is(list({whole(good)}), 1, ""));
  check("list: after one lost connection", is(list({lost, whole(good)}), 2, ""));
  check("list: after two answers cut off", is(list({cutList, cutList, whole(good)}), 3, ""));
  check("list: never", is(list({lost}), 3, "list"));
  check("list: a server in trouble", is(list({{503, 10, ""}, whole(good)}), 2, ""));
  check("list: no JSON", is(list({whole("<html>")}), 1, "bad-list"));
  check("list: no file for this panel", is(list({whole("{\"version\":\"0.6.2\",\"files\":{}}")}), 1, "bad-list"));
  check("list: a file that does not fit", is(list({whole(listWith("5001"))}), 1, "bad-list"));
  check("list: longer than 2 KB", is(list({whole(std::string(2049, ' '))}), 1, "bad-list"));
  check("list: empty", is(list({{200, 0, ""}}), 1, "bad-list"));
  gNoMemory = true;
  check("list: no memory for it", is(list({whole(good)}), 1, "memory"));
  gNoMemory = false;

  check("file: at once", is(file({whole(bytes)}), 1, ""));
  check("file: after one lost connection", is(file({lost, whole(bytes)}), 2, ""));
  check("file: cut off every time", is(file({{200, 1000, bytes.substr(0, 700)}}), 3, "download"));
  check("file: one byte less than in the list", is(file({{200, 999, bytes}}), 1, "size"));
  check("file: no size", is(file({{200, -1, bytes}}), 1, "size"));
  check("file: refused by the panel", is(file({whole(bytes)}, true), 1, "crc"));

  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
