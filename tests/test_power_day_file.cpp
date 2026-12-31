// Today's measurements of the mains in a file (src/MiniPowerDayFile.h): they
// come back after a restart, and only for the same device and the same day.
// The file system is kept in memory (tests/host_settings/LittleFS.h).
#include <LittleFS.h>
#include <cstdio>

#include "MiniPowerDayFile.h"

HostFs LittleFS;
using namespace uspmini;

static int failures = 0;
static void expect(const char* what, bool ok) {
  if (ok) return;
  ++failures;
  printf("FAIL: %s\n", what);
}

int main() {
  const int64_t midnight = dayIndex({2026, 12, 13}) * 86400 - 2 * 3600;   // in Kyiv
  constexpr uint32_t kToday = 20261213;
  const uint32_t meter = powerDaySource("192.168.1.20", 0);
  expect("another address is another device", meter != powerDaySource("192.168.1.21", 0));
  expect("another phase is another device", meter != powerDaySource("192.168.1.20", 1));

  PowerHistory day;
  loadPowerDay(LittleFS, meter, day);
  expect("no file: nothing is known", day.date == 0);

  day.record(midnight + 600, MeterSample::On);
  day.record(midnight + 900, MeterSample::Low);
  savePowerDay(LittleFS, meter, day);
  expect("the file is 84 bytes", LittleFS.files[USP_POWER_DAY_FILE].size() == 84);

  PowerHistory later;
  loadPowerDay(LittleFS, meter, later);
  later.record(midnight + 1800, MeterSample::On);
  expect("the hours before the restart are kept",
         later.at(kToday, 2) == MeterSample::On && later.at(kToday, 3) == MeterSample::Low);
  expect("the time without the panel is unknown", later.at(kToday, 4) == MeterSample::Empty);
  expect("new measurements are added", later.at(kToday, 6) == MeterSample::On);

  PowerHistory tomorrow;
  loadPowerDay(LittleFS, meter, tomorrow);
  tomorrow.record(midnight + 86400 + 1800, MeterSample::On);
  expect("a day that is over is dropped",
         tomorrow.at(kToday + 1, 2) == MeterSample::Empty &&
             tomorrow.at(kToday + 1, 6) == MeterSample::On);

  PowerHistory other;
  loadPowerDay(LittleFS, powerDaySource("192.168.1.21", 0), other);
  expect("the file of another device is not used", other.date == 0);

  auto& stored = LittleFS.files[USP_POWER_DAY_FILE];
  stored.resize(40);
  loadPowerDay(LittleFS, meter, other);
  expect("a cut file is not used", other.date == 0);

  if (failures) return 1;
  puts("PASS: today's measurements come back after a restart");
}
