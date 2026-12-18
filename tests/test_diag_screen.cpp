// Text rules of the diagnostics screen (src/MiniDiagScreen.h, F05):
// uptime, Wi-Fi signal, memory and the age of each data source, with the
// colour each value gets. Also checks that every value fits its place on
// the screen (kDiagValueChars characters at most).
#include <cassert>
#include <cstdio>
#include <cstring>
#include "MiniDiagScreen.h"
using namespace uspmini;

// The longest value the screen has room for, in characters (the value
// column is about 120 points wide; a character of the 17 px font is
// 10 points or less, but Cyrillic letters take two bytes each).
constexpr size_t kDiagValueChars = 12;

// Counts characters, not bytes: a Cyrillic letter is two bytes in UTF-8.
static size_t chars(const char* text) {
  size_t count = 0;
  for (; *text; ++text)
    if ((*text & 0xC0) != 0x80) ++count;
  return count;
}

static const DiagWords kUk{{"с", "хв", "год", "дн"}, "вимк.", "немає"};

static void uptime() {
  char out[24];
  formatUptime(out, sizeof(out), 0, "д");
  assert(!strcmp(out, "00:00"));
  formatUptime(out, sizeof(out), 59, "д");
  assert(!strcmp(out, "00:00"));
  formatUptime(out, sizeof(out), 3 * 3600 + 7 * 60 + 5, "д");
  assert(!strcmp(out, "03:07"));
  formatUptime(out, sizeof(out), 86399, "д");
  assert(!strcmp(out, "23:59"));
  formatUptime(out, sizeof(out), 86400, "д");
  assert(!strcmp(out, "1 д 00:00"));
  formatUptime(out, sizeof(out), 3 * 86400 + 4 * 3600 + 12 * 60, "д");
  assert(!strcmp(out, "3 д 04:12"));
  // The largest uptime millis() can count (about 49.7 days) still fits.
  formatUptime(out, sizeof(out), UINT32_MAX / 1000u, "д");
  assert(!strcmp(out, "49 д 17:02") && chars(out) <= kDiagValueChars);
}

static void wifi() {
  char out[16];
  assert(formatWifi(out, sizeof(out), true, -67) == DiagTone::Good && !strcmp(out, "-67 dBm"));
  assert(formatWifi(out, sizeof(out), true, -80) == DiagTone::Good);
  assert(formatWifi(out, sizeof(out), true, -81) == DiagTone::Warn && !strcmp(out, "-81 dBm"));
  assert(formatWifi(out, sizeof(out), false, 0) == DiagTone::Warn && !strcmp(out, "--"));
  assert(formatWifi(out, sizeof(out), true, -127) == DiagTone::Warn && chars(out) <= kDiagValueChars);
}

static void memory() {
  char out[24];
  formatMemory(out, sizeof(out), 31 * 1024 + 900, 18 * 1024);
  assert(!strcmp(out, "31 / 18 KB"));
  formatMemory(out, sizeof(out), 31 * 1024, UINT32_MAX);   // lowest not measured yet
  assert(!strcmp(out, "31 KB"));
  // An ESP32 has a few hundred kilobytes: still fits.
  formatMemory(out, sizeof(out), 250 * 1024, 180 * 1024);
  assert(!strcmp(out, "250 / 180 KB") && chars(out) <= kDiagValueChars);
}

// One source; a known answer is fresh unless `stale` says otherwise.
static DiagTone source(bool on, bool known, uint32_t age, bool failing, char (&out)[24],
                       bool stale = false) {
  DiagSource s;
  s.on = on;
  s.known = known;
  s.ageSec = age;
  s.fresh = known && !stale;
  s.failing = failing;
  return formatSource(out, sizeof(out), s, kUk);
}

static void sources() {
  char out[24];
  // Not in use: grey "off", also when an old failure is still recorded.
  assert(source(false, true, 5, true, out) == DiagTone::Off && !strcmp(out, "вимк."));
  // In use, no good answer yet: grey while waiting, yellow after a failure.
  assert(source(true, false, 0, false, out) == DiagTone::Off && !strcmp(out, "немає"));
  assert(source(true, false, 0, true, out) == DiagTone::Warn && !strcmp(out, "немає"));
  // A good answer: its age, yellow when the last request failed.
  assert(source(true, true, 12, false, out) == DiagTone::Good && !strcmp(out, "12 с"));
  assert(source(true, true, 5 * 60, true, out) == DiagTone::Warn && !strcmp(out, "5 хв"));
  assert(source(true, true, 30 * 3600, false, out) == DiagTone::Good && !strcmp(out, "30 год"));
  assert(source(true, true, 49 * 86400, false, out) == DiagTone::Good && !strcmp(out, "49 дн"));
  assert(chars(out) <= kDiagValueChars);
  // An old answer with no failure since (the source stopped being asked,
  // or the answers stopped without an error) never looks healthy.
  assert(source(true, true, 3 * 3600, false, out, true) == DiagTone::Warn && !strcmp(out, "3 год"));
}

// The uptime goes on past the turn of millis() (every 2^32 ms, about
// 49.7 days) instead of starting again from zero.
static void uptimeRollover() {
  Uptime up;
  assert(up.seconds(0) == 0);
  assert(up.seconds(4000) == 4);
  assert(up.seconds(UINT32_MAX) == UINT32_MAX / 1000u);
  assert(up.seconds(500) == uint32_t((0x100000000ull + 500u) / 1000u));   // first turn
  assert(up.seconds(2000) == uint32_t((0x100000000ull + 2000u) / 1000u));
  up.tick(100);                                                             // second turn,
  up.tick(UINT32_MAX);                                                      // seen by tick()
  up.tick(5);                                                               // third turn
  assert(up.seconds(1000) == uint32_t((0x300000000ull + 1000u) / 1000u));
  char out[24];
  formatUptime(out, sizeof(out), up.seconds(1000), "д");
  assert(!strcmp(out, "149 д 03:08"));
}

int main() {
  uptime();
  wifi();
  memory();
  sources();
  uptimeRollover();
  assert(kDiagRows == uint8_t(DiagRow::Shelly) + 1);
  printf("PASS: diagnostics screen: uptime and its rollover, Wi-Fi, memory, source ages, staleness and colours\n");
  return 0;
}
