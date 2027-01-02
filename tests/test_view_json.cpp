// Tries the parts of the reply of GET /api/view on a computer: the levels of
// the alert map, the days of the outage schedule and the weather
// (src/ViewJson.h).
//
// Run: python3 tools/run_host_tests.py --arduinojson DIR
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "ViewJson.h"

using namespace uspmini;

// Keeps the reply. With `limit` the client stops reading after so many bytes.
struct Capture : smalltv::Sink {
  std::string body;
  size_t limit = SIZE_MAX;
  int abandoned = 0;
  bool write(const char* data, size_t n) override {
    if (body.size() + n > limit) return false;
    body.append(data, n);
    return true;
  }
  void abandon() override { ++abandoned; }
};
using Out = smalltv::PieceWriter<128>;

// The whole reply as WebPortal.cpp puts it together: `write` adds the parts.
template <class Parts> static std::string reply(Parts write) {
  Capture sink;
  Out out(sink);
  smalltv::statusout::member(out, PSTR("{\"minute\":"), -1);
  write(out);
  out.write('}');
  out.flush();
  assert(smalltv::endReply(out, sink));
  return sink.body;
}

static void mapLevels() {
  AlertMap map;
  map.note(3, 1, false);      // area 1: all of it yellow
  map.note(4, 2, true);       // area 2: red districts only
  map.note(8, 1, false);      // area 4: yellow with red districts
  map.note(8, 2, true);
  map.note(9999, 1, true);    // area 25: yellow districts
  map.note(31, 2, false);     // area 26, Kyiv: red
  map.note(777, 2, false);    // not on the map
  const auto text = reply([&](Out& out) { smalltv::writeViewMap(out, map, true, 42); });
  assert(text == "{\"minute\":-1,\"map\":\"16070000000000000000000032\",\"mapFresh\":true,\"mapAgeSec\":42}");
  const auto old = reply([&](Out& out) { smalltv::writeViewMap(out, AlertMap{}, false, 181); });
  assert(old.find("\"mapFresh\":false,\"mapAgeSec\":181") != std::string::npos);
}

static void scheduleDays() {
  PowerDay day;
  day.count = 3;
  day.slots[0] = {0, 240, PowerSlot::NotPlanned};
  day.slots[1] = {240, 480, PowerSlot::Off};
  day.slots[2] = {600, 1440, PowerSlot::Possible};   // 08:00 to 10:00: a gap
  const auto text = reply([&](Out& out) { smalltv::writeViewDay(out, PSTR(",\"today\":"), day); });
  assert(text == "{\"minute\":-1,\"today\":[[0,240,1],[240,480,2],[600,1440,3]]}");
  const auto none = reply([](Out& out) { smalltv::writeViewDay(out, PSTR(",\"today\":"), PowerDay{}); });
  assert(none == "{\"minute\":-1,\"today\":[]}");
}

// What was measured today: one digit for five minutes, nothing of yesterday.
static void measuredDay() {
  const int64_t midnight = 1735682400;   // 1 January 2025, 00:00 in Kyiv
  const uint32_t date = dateId(kyivDay(midnight));
  PowerHistory seen;
  const auto text = [&](uint32_t day, bool byPing) {
    return reply([&](Out& out) { smalltv::writeViewFact(out, seen, day, byPing); });
  };
  assert(text(date, false) == "{\"minute\":-1}");        // nothing measured yet
  seen.record(midnight, MeterSample::On);
  seen.record(midnight + 10 * 60, MeterSample::Low);     // 00:05 was missed
  seen.record(midnight + 15 * 60, MeterSample::NoReply);
  assert(text(date, false) == "{\"minute\":-1,\"fact\":\"3021\",\"factByPing\":false}");
  assert(text(date, true).find("\"factByPing\":true") != std::string::npos);
  assert(text(date + 1, false) == "{\"minute\":-1}");    // yesterday is over
  assert(text(0, false) == "{\"minute\":-1}");
}

static Weather winter() {
  Weather w;
  w.temp = -0.4f;             // the screen shows 0, never -0
  w.feels = -6.6f;
  w.humidity = 83.5f;
  w.wind = 4.6f;
  w.code = 73;
  w.forecastDays = 2;
  w.days[0].high = 1.5f;
  w.days[0].low = -12.4f;
  strcpy(w.days[0].date, "01.01");
  strcpy(w.days[1].date, "02.01");
  return w;
}

static void weather() {
  Weather w = winter();
  const auto text = reply([&](Out& out) { smalltv::writeViewWeather(out, w, "Kyiv \"1\"", true); });
  assert(text == "{\"minute\":-1,\"weather\":{\"place\":\"Kyiv \\\"1\\\"\",\"fresh\":true,\"temp\":0,"
                 "\"feels\":-7,\"humidity\":84,\"wind\":5,\"code\":73,"
                 "\"days\":[[\"01.01\",2,-12],[\"02.01\",0,0]]}}");
  w.wind = -1;                // the service gave no wind
  w.forecastDays = 0;
  const auto less = reply([&](Out& out) { smalltv::writeViewWeather(out, w, "", false); });
  assert(less.find("wind") == std::string::npos);
  assert(less.find("\"fresh\":false") != std::string::npos);
  assert(less.find("\"days\":[]}}") != std::string::npos);
}

// Everything at its longest: eight intervals in both days, five forecast
// days and the longest name of a place. The page waits for about 1 KB at most.
template <class O> static void largest(O& out) {
  PowerDay day;
  day.count = 8;
  for (uint8_t i = 0; i < 8; ++i)
    day.slots[i] = {uint16_t(1000 + 50 * i), uint16_t(1050 + 50 * i), PowerSlot::Off};
  Weather w = winter();
  w.forecastDays = kForecastDaysMax;
  for (auto& d : w.days) {
    d.high = d.low = -40;
    strcpy(d.date, "31.12");
  }
  smalltv::writeViewMap(out, AlertMap{}, false, UINT32_MAX);
  smalltv::writeViewDay(out, PSTR(",\"today\":"), day);
  smalltv::writeViewDay(out, PSTR(",\"tomorrow\":"), day);
  PowerHistory seen;          // the whole day until its last minute
  seen.record(1735682400 + 1439 * 60, MeterSample::On);
  smalltv::writeViewFact(out, seen, seen.date, false);
  smalltv::writeViewWeather(out, w, std::string(63, 'x').c_str(), false);
}

static void sizeAndLostClient() {
  const auto text = reply([](Out& out) { largest(out); });
  std::printf("largest reply: %zu bytes\n", text.size());
  assert(text.size() < 1024);
  JsonDocument doc;
  assert(!deserializeJson(doc, text));
  assert(doc["fact"].as<std::string>().size() == 288);
  assert(doc["today"].size() == 8 && doc["weather"]["days"].size() == kForecastDaysMax);

  Capture sink;
  sink.limit = 200;           // the browser went away part way
  Out out(sink);
  largest(out);
  out.flush();
  assert(!smalltv::endReply(out, sink));
  assert(sink.abandoned == 1 && sink.body.size() <= 200);
}

int main() {
  mapLevels();
  scheduleDays();
  measuredDay();
  weather();
  sizeAndLostClient();
  std::puts("PASS: /api/view: map, schedule, measurements, weather, size, lost client");
}
