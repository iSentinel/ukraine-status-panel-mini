// Host test of the table of functions (src/MiniFunctions.h) with the fuel
// prices as its row: the real table, requests and status, with stand-ins for
// the download and for the drawing. tests/test_panel_functions.py builds it.
// What the screen looks like is checked by tests/test_screens.py.
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <string>

#include <ArduinoJson.h>

#include "Gfx.h"
#include "MiniFunctions.h"
#include "MiniFuelFeed.h"
#include "MiniScreenKit.h"

// ---- Stand-ins --------------------------------------------------------------
bool clockSynced() { return true; }
Arduino_GFX* gfxDev() { return nullptr; }   // nothing is drawn here
namespace screenkit {
uint16_t ink() { return 1; }
uint16_t muted() { return 2; }
uint16_t accent() { return 3; }
const SmoothFont& usualFont() { return kSmoothText; }
const SmoothFont& smallFont() { return kSmoothSmall; }
std::string drawnTitle;
void screenTitle(const char* title, uint16_t, uint16_t) { drawnTitle = title; }
void textRightAt(const SmoothFont&, const char*, int, int, uint16_t, uint16_t) {}
void label(uspmini::Language, const char* uk, const char*, const char*, char (&out)[24]) {
  strlcpy(out, uk, sizeof(out));
}
void dayAndTime(uint32_t, char (&)[16]) {}
void pricesAgeLine(uspmini::Language, bool, const char*, uspmini::RatesAge, uint16_t) {}
}  // namespace screenkit
template void smalltv::jsonout::text(StatusOut&, const char*);
template void smalltv::jsonout::reason(StatusOut&, const char*);

namespace uspmini {
int smoothWidth(const SmoothFont&, const char*) { return 0; }
int smoothText(const SmoothFont&, const char*, int, int, uint16_t, uint16_t) { return 0; }

int asked = 0;              // requests so far
std::string answer;         // the next file; "" is a failed request
bool MiniClient::askDataFile(const char*, uint32_t, DataFile& file, JsonDocument& doc) {
  ++asked;
  const bool good = !answer.empty() && !deserializeJson(doc, answer);
  file.status = good ? 200 : 404;
  file.error = good ? "" : "HTTP status";
  return good;
}
void MiniClient::finishDataFile(Source, DataFile& file, uint32_t pollMs, bool) {
  file.tried = true;
  file.at = millis();
  file.delay = pollMs;
}
}  // namespace uspmini

#include "MiniFuelFeed.cpp"
#include "MiniFuelFunction.cpp"
#include "MiniFunctions.cpp"

using namespace uspmini;
namespace {
// The prices were read just now, so they are not old.
const std::string kNow = std::to_string(time(nullptr));

class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};

/** What the function adds to GET /api/status. */
std::string statusOf(const PanelFunction& row) {
  Capture sink;
  smalltv::StatusOut out(sink);
  row.writeStatus(out);
  out.flush();
  return sink.body;
}

/** Every page has at most one row, and only its own. */
void testLookup() {
  for (int page = 0; page < 256; page++) {
    const PanelFunction* row = functionOf(Page(page));
    assert(bool(row) == (Page(page) == Page::Fuel));
    if (row) assert(row->page == Page(page));
  }
}

/** Not shown: nothing is asked, and the status says so. Shown: the file of
 *  the chosen chains is asked once, and then not before the wait is over. */
void testTurns(const PanelFunction& row, const ClockSettings& clock) {
  MiniClient client;
  row.configure(client, clock, false);
  assert(!row.due(millis()));
  row.fetch(client, millis());   // a call out of turn asks for nothing
  assert(asked == 0);
  assert(statusOf(row).find(R"(,"miniFuelError":"disabled","miniFuelHttp":0)") == 0);

  row.configure(client, clock, true);
  assert(row.due(millis()));
  assert(statusOf(row).find(R"(,"miniFuelError":"not checked")") == 0);
  const uint32_t before = row.drawKey(clock);
  answer = R"({"v":1,"t":)" + kNow + R"(,"n":{"wog":{"t":)" + kNow + R"(,"a95":8190,"dp":9490}}})";
  row.fetch(client, millis());
  assert(asked == 1 && !row.due(millis()) && row.due(millis() + kFuelPollMs));
  assert(row.drawKey(clock) != before);   // the screen draws the new prices
}

/** The names and the order of the status that programs already read. */
void testStatus(const PanelFunction& row) {
  const std::string text = statusOf(row);
  std::string expected = R"(,"miniFuelError":"","miniFuelHttp":200)";
#if USP_MINI_FUEL_AVERAGE
  expected += R"(,"miniFuelAverage":true,"miniFuelAverageReceipt":{"selected":false,)"
              R"("tried":false,"lastOk":false,"http":0,"fileTime":0,"dataTime":0,)"
              R"("age":"disabled"})";
#endif
  expected += R"(,"miniFuelTime":)" + kNow + R"(,"miniFuelChains":1,)"
              R"("miniFuelPrices":{"wog":{"old":false,"a95":8190,"dp":9490}})";
  if (text != expected) std::printf("got  %s\nwant %s\n", text.c_str(), expected.c_str());
  assert(text == expected);
}

void testTitle(const PanelFunction& row) {
  row.drawTitle(Language::Uk, 0);
  assert(screenkit::drawnTitle == "Пальне");
}
}  // namespace

int main() {
  ClockSettings clock{};
  clock.miniFuelList = kFuelDefault;
  const PanelFunction* row = functionOf(Page::Fuel);
  assert(row);
  testLookup();
  testTurns(*row, clock);
  testStatus(*row);
  testTitle(*row);
  std::puts("PASS: the table of functions: pages, turns and status of the fuel prices");
}
