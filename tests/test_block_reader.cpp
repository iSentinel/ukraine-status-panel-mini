// Tries the reader that takes an answer from the connection in blocks
// (src/MiniBlockReader.h) with the lists that go through it: the alert list
// (the panel's own region and the alert map), the target list and the outage
// schedule summary. The crypto prices have their own test,
// tests/test_ticker_stream.cpp.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_block_reader.cpp -o /tmp/test_blocks
//   /tmp/test_blocks
#define USP_MINI_ALERT_MAP 1
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "MiniAlertMap.h"
#include "MiniBlockReader.h"
#include "MiniRegionalEvidence.h"
#include "MiniRegionalFraming.h"
#include "MiniRegionalTargets.h"
#include "StreamingSummary.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failed;
}

// A connection that behaves as a test tells it to. It ends after `data`.
struct Connection {
  std::string data;
  size_t portion = 4096;     // most bytes it hands over at once
  bool emptyReads = false;   // every second read gives nothing
  size_t failAt = SIZE_MAX;  // from this byte on a read fails
  size_t lateAt = SIZE_MAX;  // the time is up once so many bytes were read
  bool silent = false;       // stays open after the last byte
  size_t closeAt = SIZE_MAX; // here available() says 0 once; the rest and the
                             // end of the connection come right after that
  size_t at = 0;
  unsigned calls = 0;        // available() and read() together
  bool gaveNothing = false;
  bool closed = false;

  static unsigned waits;     // how often the reader waited
  bool expired() const { return at >= lateAt || waits > 1000; }
  bool connected() const { return !closed && (silent || at < data.size()); }
  int available() {
    ++calls;
    if (at >= closeAt && !closed) {
      closed = true;
      return 0;
    }
    return int(std::min(portion, data.size() - at));
  }
  int read(uint8_t* to, size_t size) {
    ++calls;
    if (at >= failAt) return -1;
    if (emptyReads && (gaveNothing = !gaveNothing)) return 0;
    size = std::min(size, std::min(portion, data.size() - at));
    std::memcpy(to, data.data() + at, size);
    at += size;
    return int(size);
  }
};
unsigned Connection::waits = 0;

using Blocks = BlockReader<Connection>;
using Body = FramedReader<Blocks>;
constexpr uint32_t kBodyLimit = 65535;   // kRegionalMax of MiniClient.cpp

// Reads an answer the way ParserSink in MiniClient.cpp does. `length` is its
// Content-Length, -1 when it comes in chunks. An answer whose time is up at
// the end is not used, as in readBody().
template<template<class> class Parser, class Out>
static bool receive(Connection& connection, int length, const RegionalChoice& choice, Out& out) {
  Connection::waits = 0;
  Blocks blocks(connection, []() { ++Connection::waits; });
  Body body(blocks, length, length < 0, kBodyLimit);
  Parser<Body> parser(body);
  parser.setChoice(choice);
  return parser.parse(choice.region, out) && body.complete() && !connection.expired();
}

static std::string chunks(const std::string& body, size_t size) {
  std::string out;
  char head[16];
  for (size_t at = 0; at < body.size(); at += size) {
    const std::string part = body.substr(at, size);
    std::snprintf(head, sizeof(head), "%zx\r\n", part.size());
    out += head + part + "\r\n";
  }
  return out + "0\r\n\r\n";
}
static std::string record(const char* key, const char* oblast, const char* level) {
  return std::string("{\"key\":\"") + key + "\",\"name\":\"" + key + "\",\"oblast\":\"" +
         oblast + "\",\"since\":\"2026-12-23T10:00:00Z\",\"level\":\"" + level + "\"}";
}
static std::string list(const std::string& raions, const std::string& oblasts) {
  return "{\"version\":7,\"updatedAt\":\"2026-12-23T10:05:00Z\",\"raions\":[" + raions +
         "],\"oblasts\":[" + oblasts + "]}";
}

static const std::string kList =
    list(record("сумський", "Сумська область", "red") + "," +
             record("бучанський", "Київська область", "yellow"),
         record("харківська", "Харківська область", "red"));

// The result for one region, read straight from the text without a connection.
struct TextReader {
  const std::string& text;
  size_t at = 0;
  int next() { return at < text.size() ? (unsigned char)text[at++] : -1; }
};
static RegionalFrame expected(const RegionalChoice& choice) {
  TextReader text{kList};
  RegionalParser<TextReader> parser(text);
  parser.setChoice(choice);
  RegionalFrame frame;
  check("the list itself is good", parser.parse(choice.region, frame));
  return frame;
}
static bool same(const RegionalFrame& a, const RegionalFrame& b) {
  return a.evidence == b.evidence && a.version == b.version && a.entries == b.entries &&
         a.matched == b.matched && !std::strcmp(a.updatedAt, b.updatedAt);
}

// The panel's own region: every size of a portion, a length and chunks.
static void testOwnRegion() {
  const std::string chunked = chunks(kList, 100);
  bool good = true;
  for (const RegionalChoice& choice :
       {RegionalChoice(20, ""), RegionalChoice(20, "сумський"), RegionalChoice(20, "роменський"),
        RegionalChoice(14, ""), RegionalChoice(22, ""), RegionalChoice(27, "")}) {
    const RegionalFrame want = expected(choice);
    for (size_t portion : {1, 2, 7, 127, 128, 129, 4096})
      for (bool emptyReads : {false, true})
        for (bool inChunks : {false, true}) {
          Connection connection{inChunks ? chunked : kList, portion, emptyReads};
          RegionalFrame frame;
          good = good && receive<RegionalParser>(connection, inChunks ? -1 : int(kList.size()),
                                                 choice, frame) && same(frame, want);
        }
  }
  check("the own region's result is right for every way the bytes come", good);
}

static void testTargets() {
  const std::string text =
      "{\"threats\":[{\"id\":\"1\",\"type\":\"missile\",\"region\":\"Сумська область\"},"
      "{\"id\":\"2\",\"type\":\"uav\",\"region\":\"Львівська область\"}]}";
  bool good = true;
  for (size_t portion : {1, 7, 128, 4096})
    for (bool inChunks : {false, true}) {
      Connection connection{inChunks ? chunks(text, 50) : text, portion};
      RegionalTargets found;
      good = good && receive<TargetScanner>(connection, inChunks ? -1 : int(text.size()),
                                            RegionalChoice(20), found) &&
             found.total == 2 && found.matched == 1 && found.bits != 0;
    }
  check("the target list is read, with a length and in chunks", good);
}

// Everything that can go wrong on the way: the answer is then not used.
static void testFaults() {
  const std::string chunked = chunks(kList, 100);
  bool cut = true, broken = true, late = true, silent = true, bounded = true;
  for (bool inChunks : {false, true}) {
    const std::string& data = inChunks ? chunked : kList;
    const int length = inChunks ? -1 : int(kList.size());
    RegionalFrame frame;
    for (size_t at = 0; at < data.size(); ++at) {
      Connection closed{data.substr(0, at)};
      cut = cut && !receive<RegionalParser>(closed, length, RegionalChoice(20), frame);
      Connection error{data, 16};
      error.failAt = at / 16 * 16;   // the start of a portion
      broken = broken && !receive<RegionalParser>(error, length, RegionalChoice(20), frame);
      Connection slow{data, 16};
      slow.lateAt = at;
      late = late && !receive<RegionalParser>(slow, length, RegionalChoice(20), frame);
      Connection hung{data.substr(0, at)};
      hung.silent = true;
      silent = silent && !receive<RegionalParser>(hung, length, RegionalChoice(20), frame);
      bounded = bounded && Connection::waits <= 1001;
    }
  }
  check("an answer that ends too early is refused", cut);
  check("a read that fails refuses the answer", broken);
  check("an answer whose time is up is refused, wherever that happens", late);
  check("a server that goes silent: refused when the time is up", silent && bounded);
}

// The last bytes come together with the end of the connection, just after
// available() said 0. The ESP8266 then says "not connected" although they
// wait to be read (issue #445).
static void testEndWithLastBytes() {
  bool good = true;
  for (bool inChunks : {false, true}) {
    const std::string data = inChunks ? chunks(kList, 100) : kList;
    for (size_t at = 0; at < data.size(); at += 16) {
      Connection connection{data, 16};
      connection.closeAt = at;
      RegionalFrame frame;
      good = good && receive<RegionalParser>(connection, inChunks ? -1 : int(kList.size()),
                                             RegionalChoice(20), frame);
    }
  }
  check("bytes that come with the end of the connection are read", good);
}

// The time is up while bytes are still in the block: they may come, at most
// one block of them, but nothing more is taken from the connection.
static void testLateBlock() {
  Connection connection{std::string(1000, 'x')};
  connection.lateAt = 128;
  Connection::waits = 0;
  Blocks blocks(connection, []() {});
  int given = 0;
  while (blocks.next() >= 0) ++given;
  check("after the time limit at most the rest of one block comes",
        given == 128 && connection.at == 128 && blocks.next() == -1);
  RegionalFrame frame;
  Connection last{kList};   // the limit passes with the last block
  last.lateAt = kList.size();
  check("a whole list is refused too when its last block came too late",
        !receive<RegionalParser>(last, int(kList.size()), RegionalChoice(20), frame));
}

// An alert in the whole country: every region and six districts in each.
static std::string fullList() {
  static const char* const kRegions[] = {
      "Вінницька область", "Волинська область", "Дніпропетровська область",
      "Донецька область", "Житомирська область", "Закарпатська область",
      "Запорізька область", "Івано-Франківська область", "Київська область",
      "Кіровоградська область", "Луганська область", "Львівська область",
      "Миколаївська область", "Одеська область", "Полтавська область",
      "Рівненська область", "Сумська область", "Тернопільська область",
      "Харківська область", "Херсонська область", "Хмельницька область",
      "Черкаська область", "Чернівецька область", "Чернігівська область",
      "Автономна Республіка Крим", "м. Київ"};
  std::string regions, districts;
  for (const char* name : kRegions) {
    regions += (regions.empty() ? "" : ",") + record("вся_область_довга_назва", name, "red");
    for (int i = 0; i < 6; ++i)
      districts += (districts.empty() ? "" : ",") +
                   record("довга_назва_району_області_ський", name, i % 2 ? "red" : "yellow");
  }
  return list(districts, regions);
}

// Each call to the connection costs the ESP8266 about a tenth of a
// millisecond: byte by byte a list of 41 KB took more than 4 seconds.
static void testFullList() {
  const std::string text = fullList();
  check("the full list is longer than 40 KB", text.size() > 40000);
  Connection connection{chunks(text, 1000), 512};
  AlertMap map;
  RegionalChoice choice(20, "");
  choice.map = &map;
  RegionalFrame frame;
  check("the full list is read, with an alert in all 26 regions",
        receive<RegionalParser>(connection, -1, choice, frame) &&
            map.alerts() == kMapAreas && frame.matched > 0);
  check("the connection is asked in blocks, not for each byte",
        connection.calls < connection.data.size() / 50);
}

// Reads a schedule summary the way SummarySink in MiniClient.cpp does. An
// answer whose time is up at the end is not used, as in readBody().
static bool receiveSummary(Connection& connection, int length, int64_t now, PowerSummary& out) {
  Connection::waits = 0;
  Blocks blocks(connection, []() { ++Connection::waits; });
  Body body(blocks, length, length < 0, StreamingSummary::kCap);
  StreamingSummary parser;
  for (int c = body.next(); c >= 0; c = body.next()) {
    const char byte = char(c);
    if (!parser.feed(&byte, 1)) return false;
  }
  return body.complete() && parser.finish(now, out) && out.real && !connection.expired();
}

// A good summary of exactly `size` bytes: a long list of outage groups, and
// a note that fills the rest.
static std::string longSummary(size_t size) {
  const std::string head = R"({"rev":42,"demo":false,"at":"2026-12-21T12:00:00Z","groups":[)";
  const std::string middle = R"(],"note":")", tail = "\"}";
  std::string groups;
  for (int i = 0; groups.size() + 200 < size; ++i)
    groups += (i ? "," : "") + std::string(R"({"id":"група )") + std::to_string(i) +
              R"(","off":[[480,720],[1080,1260]]})";
  std::string out = head + groups + middle;
  return out + std::string(size - out.size() - tail.size(), 'x') + tail;
}

// A summary as the service sent it on 2026-12-30: the same notice about
// emergency outages, with its whole text, for each of `regions` regions.
static std::string emergencySummary(int regions) {
  std::string notice;
  while (notice.size() < 370) notice += "аварійні відключення діють у області, ";
  std::string regimes;
  for (int i = 0; i < regions; ++i)
    regimes += (i ? "," : "") + std::string(R"({"scope":"UA-)") + std::to_string(10 + i) +
               R"(","kind":"emergency","start":"2026-12-21T06:52:50Z",)"
               R"("source":"t.me/Ukrenergo/5795#782b3dce",)"
               R"("posted_at":"2026-12-21T06:52:50Z","text":")" + notice + "\"}";
  return R"({"at":"2026-12-21T12:00:00.506282763Z","demo":false,"fact_delay_min":30,)"
         R"("fact_enabled":true,"oblasts_total":27,"operators_fresh":15,)"
         R"("operators_total":25,"regimes":[)" + regimes +
         R"(],"rev":117554,"summary":{"groups":234,"groups_off":111,"emergency":false,)"
         R"("regime":{"scope":"national","kind":"gpv","queues_from":1,"queues_to":3,)"
         R"("text":"Завтра у більшості областей"}}})";
}

// Emergency outages in many regions make the summary longer than 8,192
// bytes. The old limit refused it, and the panel lost the schedule.
static void testEmergencySummary() {
  Stamp at;
  check("the time of the emergency summary is good", parseStamp("2026-12-21T12:00:00Z", at));
  for (int regions : {15, 25, 50}) {
    const std::string text = emergencySummary(regions);
    Connection connection{text, 512};
    PowerSummary out{};
    const bool good = receiveSummary(connection, int(text.size()), at.epoch, out);
    std::printf("     %d notices: %u bytes\n", regions, unsigned(text.size()));
    check("the summary is longer than the old limit", text.size() > 8192);
    check("a summary with many emergency notices is read", good && out.rev == 117554);
  }
}

// A schedule summary close to the limit (issue 404).
static void testLongSummary() {
  Stamp at;
  check("the time of the summary is good", parseStamp("2026-12-21T12:00:00Z", at));
  const std::string text = longSummary(StreamingSummary::kCap);
  const std::string over = longSummary(StreamingSummary::kCap + 1);
  bool good = true, tooLong = true, cut = true, late = true, blocks = true;
  for (bool inChunks : {false, true}) {
    const std::string data = inChunks ? chunks(text, 1000) : text;
    const int length = inChunks ? -1 : int(text.size());
    for (size_t portion : {1, 7, 128, 4096}) {
      Connection connection{data, portion};
      PowerSummary out{};
      good = good && receiveSummary(connection, length, at.epoch, out) && out.rev == 42 &&
             out.at == at.epoch;
      if (portion == 4096) blocks = blocks && connection.calls < data.size() / 50;
    }
    Connection longer{inChunks ? chunks(over, 1000) : over};
    PowerSummary out{7, at.epoch - 30, true, 0};
    tooLong = tooLong && !receiveSummary(longer, inChunks ? -1 : int(over.size()), at.epoch, out);
    // Every place near both ends, and every 31st between them (31 has no
    // common factor with the blocks): all places would take minutes.
    for (size_t end = 0; end < data.size();
         end += end < 200 || end + 200 > data.size() ? 1 : 31) {
      Connection closed{data.substr(0, end)};
      cut = cut && !receiveSummary(closed, length, at.epoch, out);
      Connection slow{data};
      slow.lateAt = end;
      late = late && !receiveSummary(slow, length, at.epoch, out);
    }
    Connection last{data};   // the limit passes with the last block
    last.lateAt = data.size();
    late = late && !receiveSummary(last, length, at.epoch, out);
  }
  check("a schedule summary as long as the limit is read, with a length and in chunks", good);
  check("it is asked for in blocks, not for each byte", blocks);
  check("one byte more is refused", tooLong);
  check("a summary that is cut short is refused", cut);
  check("a summary whose time is up is refused, wherever that happens", late);
}

int main() {
  testOwnRegion();
  testTargets();
  testFaults();
  testEndWithLastBytes();
  testLateBlock();
  testFullList();
  testLongSummary();
  testEmergencySummary();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
