// Tries the occupied territory of the alert map on a computer: the table in
// the firmware (src/MiniOccupiedArea.h) and how it is read for the map of
// Ukraine and for one enlarged region (src/MiniOccupied.h). The drawn
// screens are the cases "map-occupied-..." and "oblast-occupied-..." of
// tests/test_screens.py.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_include \
//       tests/test_occupied.cpp -o /tmp/test_occupied
//   /tmp/test_occupied
#define USP_MINI_ALERT_MAP 1
#include <cstdio>

#include "MiniAlertMap.h"
#include "MiniAlertMapShapes.h"
#include "MiniOccupied.cpp"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failed;
}

struct Town { const char* name; uint16_t region; float lat, lon; bool occupied; };
// Large towns that are far enough from the front line of the data.
static const Town kTowns[] = {
    {"Simferopol", 9999, 44.952f, 34.102f, true},  {"Kerch", 9999, 45.357f, 36.468f, true},
    {"Luhansk", 16, 48.574f, 39.308f, true},       {"Donetsk", 28, 48.003f, 37.805f, true},
    {"Mariupol", 28, 47.097f, 37.543f, true},      {"Melitopol", 12, 46.849f, 35.365f, true},
    {"Berdiansk", 12, 46.767f, 36.799f, true},     {"Henichesk", 23, 46.177f, 34.799f, true},
    {"Kyiv", 31, 50.450f, 30.523f, false},         {"Kharkiv", 22, 49.993f, 36.231f, false},
    {"Zaporizhzhia", 12, 47.839f, 35.140f, false}, {"Dnipro", 9, 48.465f, 35.046f, false},
    {"Mykolaiv", 17, 46.975f, 31.995f, false},     {"Odesa", 18, 46.482f, 30.723f, false},
    {"Sumy", 20, 50.908f, 34.798f, false},         {"Lviv", 27, 49.840f, 24.030f, false}};

/** Is the point of the picture occupied? Reads the table from its start. */
static bool occupiedAt(int x, int y) {
  OccupiedReader reader;
  reader.row(y);
  return reader.at(x);
}

static void testTable() {
  size_t at = 0;
  int rows = 0;
  bool good = true;
  while (at < sizeof(kOccupiedRuns) && rows < kOccupiedRows) {
    const int count = kOccupiedRuns[at++];
    good = good && count <= kMaxOccupiedChanges && at + count <= sizeof(kOccupiedRuns);
    for (int i = 1; good && i < count; ++i)
      good = kOccupiedRuns[at + i - 1] < kOccupiedRuns[at + i];
    at += count;
    ++rows;
  }
  check("the table has every row, in order, and nothing more",
        good && rows == kOccupiedRows && at == sizeof(kOccupiedRuns));
  check("the rows reach the bottom of the picture",
        kOccupiedRows * kOccupiedCell >= kPictureHeight);
}

static void testTowns() {
  bool map = true, enlarged = true;
  for (const Town& town : kTowns) {
    const int x = int((town.lon - kPictureWest) * kPicturePerLon);
    const int y = int((kPictureNorth - town.lat) * kPicturePerLat);
    const bool ok = occupiedAt(x, y) == town.occupied;
    if (!ok) std::printf("%s\n", town.name);
    map = map && ok;
    uint8_t roomX, roomY;
    const uint8_t area = mapArea(town.region);
    const OblastPicture picture(area);
    enlarged = enlarged && oblastPoint(area, town.lat, town.lon, roomX, roomY) &&
               occupiedAt(picture.x(roomX), picture.y(roomY)) == town.occupied;
  }
  check("large towns on the map are on the right side", map);
  check("and in their enlarged region too", enlarged);
}

// The drawing asks for the rows of the screen, so it leaves some out.
static void testRows() {
  OccupiedReader once;
  bool same = true;
  for (int y = 0; y < kMapHeight; ++y) {
    const int row = picturePoint(y, kMapHeight, kPictureHeight);
    once.row(row);
    for (int x = 0; x < kMapWidth; ++x) {
      const int point = picturePoint(x, kMapWidth, kPictureWidth);
      same = same && point < kPictureWidth && once.at(point) == occupiedAt(point, row);
    }
  }
  check("reading on from row to row finds the same", same);
  once.row(100000);
  check("a row below the picture is not read", !once.at(-1) && !once.at(0));
}

static void testRooms() {
  bool inside = true;
  for (uint8_t area = 1; area <= kMapAreas; ++area) {
    const OblastPicture picture(area);
    for (int x = 1; x < kOblastWidth; ++x) inside = inside && picture.x(x) >= picture.x(x - 1);
    for (int y = 1; y < kOblastHeight; ++y) inside = inside && picture.y(y) >= picture.y(y - 1);
  }
  check("the rows of an enlarged region go from top to bottom", inside);
}

// The level of the alert must be seen on the occupied territory: also its
// stripes, two points wide on the map and four in an enlarged region.
static void testAlertStaysVisible() {
  bool map = true, enlarged = true;
  for (int y = 0; y < 8; ++y) {
    int level = 0, ground = 0, wideLevel = 0, wideGround = 0;
    for (int x = 0; x < 8; ++x) {
      if (occupiedDot(x, y)) continue;
      ++(((x + y) & 3) < 2 ? level : ground);
      ++(((x + y) & 7) < 4 ? wideLevel : wideGround);
    }
    map = map && level == 2 && ground == 2;
    enlarged = enlarged && wideLevel == 2 && wideGround == 2;
  }
  check("half of every stripe stays on the map", map);
  check("and in an enlarged region", enlarged);
}

int main() {
  testTable();
  testTowns();
  testRows();
  testRooms();
  testAlertStaysVisible();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
