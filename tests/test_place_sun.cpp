// Host test of sunrise and sunset (src/SunTimes.cpp) for places all over
// the world, the way the panel works them out for its main place (city 1).
//
// The panel is used in Ukraine and abroad, so the places here are in both
// halves of the Earth, east and west of Greenwich, near the equator and
// beyond the polar circle. Each is checked on four days of 2027: the two
// equinoxes and the two solstices, with the UTC offset the place has on
// that day (summer time included).
//
// The expected times were worked out on a computer with the Python package
// astral 3.2 (NOAA formulas, sun centre 0.833 degrees below the horizon,
// the same horizon as the panel) and rounded to whole minutes. The panel
// may differ by up to kSlackMin minutes: it counts in float to save time
// on the ESP8266.
//
// Build and run from the project folder (tools/run_host_tests.py does the
// same; tests/host_include stands in for the chip's <pgmspace.h>):
//   g++ -std=c++17 -I src -I tests/host_include tests/test_place_sun.cpp -o /tmp/t
//   /tmp/t
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "SunTimes.cpp"
#include "MiniCities.h"

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void check(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// One place on one day and what the sun does there.
struct SunCase {
  const char* place;
  float lat, lon;     // degrees, north and east are positive
  int month, day;     // in 2027
  int offsetMin;      // UTC offset of the place on that day, in minutes
  SunKind kind;       // normal day, polar day or polar night
  int rise, set;      // minutes since local midnight (normal days only)
};

// Places of the built-in list and places abroad. Reykjavik in June: the
// sun sets after midnight (00:03), so "set" is smaller than "rise".
// Tromso: polar day in June, polar night in December.
const SunCase kCases[] = {
    {"Kyiv", 50.45f, 30.52f, 3, 20, 120, SUN_NORMAL, 362, 1090},
    {"Kyiv", 50.45f, 30.52f, 6, 21, 180, SUN_NORMAL, 287, 1273},
    {"Kyiv", 50.45f, 30.52f, 9, 23, 180, SUN_NORMAL, 405, 1134},
    {"Kyiv", 50.45f, 30.52f, 12, 21, 120, SUN_NORMAL, 476, 956},
    {"Lviv", 49.84f, 24.03f, 3, 20, 120, SUN_NORMAL, 388, 1116},
    {"Lviv", 49.84f, 24.03f, 6, 21, 180, SUN_NORMAL, 316, 1296},
    {"Lviv", 49.84f, 24.03f, 9, 23, 180, SUN_NORMAL, 431, 1160},
    {"Lviv", 49.84f, 24.03f, 12, 21, 120, SUN_NORMAL, 499, 984},
    {"Kharkiv", 49.99f, 36.23f, 3, 20, 120, SUN_NORMAL, 339, 1067},
    {"Kharkiv", 49.99f, 36.23f, 6, 21, 180, SUN_NORMAL, 266, 1248},
    {"Kharkiv", 49.99f, 36.23f, 9, 23, 180, SUN_NORMAL, 383, 1112},
    {"Kharkiv", 49.99f, 36.23f, 12, 21, 120, SUN_NORMAL, 451, 935},
    {"Uzhhorod", 48.62f, 22.3f, 3, 20, 120, SUN_NORMAL, 395, 1123},
    {"Uzhhorod", 48.62f, 22.3f, 6, 21, 180, SUN_NORMAL, 329, 1297},
    {"Uzhhorod", 48.62f, 22.3f, 9, 23, 180, SUN_NORMAL, 438, 1167},
    {"Uzhhorod", 48.62f, 22.3f, 12, 21, 120, SUN_NORMAL, 501, 997},
    {"Odesa", 46.48f, 30.73f, 3, 20, 120, SUN_NORMAL, 361, 1089},
    {"Odesa", 46.48f, 30.73f, 6, 21, 180, SUN_NORMAL, 304, 1253},
    {"Odesa", 46.48f, 30.73f, 9, 23, 180, SUN_NORMAL, 405, 1133},
    {"Odesa", 46.48f, 30.73f, 12, 21, 120, SUN_NORMAL, 458, 972},
    {"Warsaw", 52.23f, 21.01f, 3, 20, 60, SUN_NORMAL, 340, 1068},
    {"Warsaw", 52.23f, 21.01f, 6, 21, 120, SUN_NORMAL, 255, 1261},
    {"Warsaw", 52.23f, 21.01f, 9, 23, 120, SUN_NORMAL, 383, 1113},
    {"Warsaw", 52.23f, 21.01f, 12, 21, 60, SUN_NORMAL, 463, 925},
    {"London", 51.51f, -0.13f, 3, 20, 0, SUN_NORMAL, 364, 1093},
    {"London", 51.51f, -0.13f, 6, 21, 60, SUN_NORMAL, 283, 1281},
    {"London", 51.51f, -0.13f, 9, 23, 60, SUN_NORMAL, 408, 1137},
    {"London", 51.51f, -0.13f, 12, 21, 0, SUN_NORMAL, 484, 953},
    {"New York", 40.71f, -74.01f, 3, 20, -240, SUN_NORMAL, 420, 1148},
    {"New York", 40.71f, -74.01f, 6, 21, -240, SUN_NORMAL, 325, 1230},
    {"New York", 40.71f, -74.01f, 9, 23, -240, SUN_NORMAL, 405, 1132},
    {"New York", 40.71f, -74.01f, 12, 21, -300, SUN_NORMAL, 437, 991},
    {"Tokyo", 35.68f, 139.69f, 3, 20, 540, SUN_NORMAL, 346, 1072},
    {"Tokyo", 35.68f, 139.69f, 6, 21, 540, SUN_NORMAL, 266, 1140},
    {"Tokyo", 35.68f, 139.69f, 9, 23, 540, SUN_NORMAL, 330, 1058},
    {"Tokyo", 35.68f, 139.69f, 12, 21, 540, SUN_NORMAL, 407, 991},
    {"Sydney", -33.87f, 151.21f, 3, 20, 660, SUN_NORMAL, 418, 1147},
    {"Sydney", -33.87f, 151.21f, 6, 21, 600, SUN_NORMAL, 420, 1014},
    {"Sydney", -33.87f, 151.21f, 9, 23, 600, SUN_NORMAL, 344, 1072},
    {"Sydney", -33.87f, 151.21f, 12, 21, 660, SUN_NORMAL, 341, 1205},
    {"Singapore", 1.29f, 103.85f, 3, 20, 480, SUN_NORMAL, 429, 1155},
    {"Singapore", 1.29f, 103.85f, 6, 21, 480, SUN_NORMAL, 421, 1152},
    {"Singapore", 1.29f, 103.85f, 9, 23, 480, SUN_NORMAL, 414, 1140},
    {"Singapore", 1.29f, 103.85f, 12, 21, 480, SUN_NORMAL, 421, 1144},
    {"Quito", -0.18f, -78.47f, 3, 20, -300, SUN_NORMAL, 378, 1104},
    {"Quito", -0.18f, -78.47f, 6, 21, -300, SUN_NORMAL, 373, 1099},
    {"Quito", -0.18f, -78.47f, 9, 23, -300, SUN_NORMAL, 363, 1089},
    {"Quito", -0.18f, -78.47f, 12, 21, -300, SUN_NORMAL, 368, 1096},
    {"Ushuaia", -54.8f, -68.3f, 3, 20, -180, SUN_NORMAL, 454, 1186},
    {"Ushuaia", -54.8f, -68.3f, 6, 21, -180, SUN_NORMAL, 599, 1031},
    {"Ushuaia", -54.8f, -68.3f, 9, 23, -180, SUN_NORMAL, 440, 1173},
    {"Ushuaia", -54.8f, -68.3f, 12, 21, -180, SUN_NORMAL, 292, 1331},
    {"Reykjavik", 64.15f, -21.94f, 3, 20, 0, SUN_NORMAL, 450, 1182},
    {"Reykjavik", 64.15f, -21.94f, 6, 21, 0, SUN_NORMAL, 176, 3},
    {"Reykjavik", 64.15f, -21.94f, 9, 23, 0, SUN_NORMAL, 433, 1166},
    {"Reykjavik", 64.15f, -21.94f, 12, 21, 0, SUN_NORMAL, 683, 928},
    {"Tromso", 69.65f, 18.96f, 3, 20, 60, SUN_NORMAL, 345, 1080},
    {"Tromso", 69.65f, 18.96f, 6, 21, 120, SUN_POLAR_DAY, 0, 0},
    {"Tromso", 69.65f, 18.96f, 9, 23, 120, SUN_NORMAL, 387, 1124},
    {"Tromso", 69.65f, 18.96f, 12, 21, 60, SUN_POLAR_NIGHT, 0, 0},
    {"Honolulu", 21.31f, -157.86f, 3, 20, -600, SUN_NORMAL, 396, 1122},
    {"Honolulu", 21.31f, -157.86f, 6, 21, -600, SUN_NORMAL, 351, 1156},
    {"Honolulu", 21.31f, -157.86f, 9, 23, -600, SUN_NORMAL, 381, 1106},
    {"Honolulu", 21.31f, -157.86f, 12, 21, -600, SUN_NORMAL, 425, 1075},
    {"Auckland", -36.85f, 174.76f, 3, 20, 780, SUN_NORMAL, 443, 1173},
    {"Auckland", -36.85f, 174.76f, 6, 21, 720, SUN_NORMAL, 454, 1031},
    {"Auckland", -36.85f, 174.76f, 9, 23, 720, SUN_NORMAL, 370, 1097},
    {"Auckland", -36.85f, 174.76f, 12, 21, 780, SUN_NORMAL, 358, 1239},
    {"Kathmandu", 27.72f, 85.32f, 3, 20, 345, SUN_NORMAL, 368, 1094},
    {"Kathmandu", 27.72f, 85.32f, 6, 21, 345, SUN_NORMAL, 309, 1142},
    {"Kathmandu", 27.72f, 85.32f, 9, 23, 345, SUN_NORMAL, 353, 1080},
    {"Kathmandu", 27.72f, 85.32f, 12, 21, 345, SUN_NORMAL, 410, 1033},
};

// Allowed difference from the expected time, in minutes.
constexpr int kSlackMin = 2;

// Difference between two times of day in minutes, across midnight too
// (23:59 and 00:01 are 2 minutes apart).
int minutesApart(int a, int b) {
  const int d = std::abs(a - b) % 1440;
  return d > 720 ? 1440 - d : d;
}

// The panel's sun times for one case match the expected ones.
void checkCase(const SunCase& c) {
  const SunTimes t = sunTimes(c.lat, c.lon, 2027, c.month, c.day, c.offsetMin);
  char what[96];
  std::snprintf(what, sizeof what, "%s on %02d.%02d: kind %d, expected %d", c.place,
                c.day, c.month, int(t.kind), int(c.kind));
  check(what, t.kind == c.kind);
  if (c.kind != SUN_NORMAL || t.kind != SUN_NORMAL) return;
  std::snprintf(what, sizeof what, "%s on %02d.%02d: sunrise %d min, expected %d",
                c.place, c.day, c.month, t.rise, c.rise);
  check(what, minutesApart(t.rise, c.rise) <= kSlackMin);
  std::snprintf(what, sizeof what, "%s on %02d.%02d: sunset %d min, expected %d",
                c.place, c.day, c.month, t.set, c.set);
  check(what, minutesApart(t.set, c.set) <= kSlackMin);
}

// The status text shows each kind of day in its own way.
void statusTexts() {
  char text[16];
  sunTimesText({SUN_NORMAL, 176, 3}, text, sizeof text);
  check("a sunset after midnight is written as it is", std::strcmp(text, "02:56-00:03") == 0);
  sunTimesText({SUN_POLAR_DAY, 0, 0}, text, sizeof text);
  check("polar day text", std::strcmp(text, "polar day") == 0);
  sunTimesText({SUN_POLAR_NIGHT, 0, 0}, text, sizeof text);
  check("polar night text", std::strcmp(text, "polar night") == 0);
}

// The weather address of every place: south and west are written with a
// minus sign and five decimals, and the address fits its buffer.
void weatherAddresses() {
  for (const SunCase& c : kCases) {
    char url[320], expected[64];
    const bool made = uspmini::weatherUrl(c.lat, c.lon, url, sizeof url, 3);
    std::snprintf(expected, sizeof expected, "latitude=%.5f&longitude=%.5f",
                  double(c.lat), double(c.lon));
    check(c.place, made && std::strstr(url, expected));
  }
}

}  // namespace

int main() {
  for (const SunCase& c : kCases) checkCase(c);
  statusTexts();
  weatherAddresses();
  std::printf("%s: %u places and days\n", failed ? "SOME CHECKS FAILED" : "PASS",
              unsigned(sizeof kCases / sizeof kCases[0]));
  return failed ? 1 : 0;
}
