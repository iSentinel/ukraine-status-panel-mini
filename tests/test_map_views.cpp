// Tries the two views of the alert map on a computer: whose turn it is
// (src/MiniMapViews.h), the kinds of threats of all regions from the bytes
// of the target list to the signs (src/MiniRegionalTargets.h,
// src/MiniAlertMapStore.h), the outlines of the enlarged regions
// (src/MiniOblastOutline.h) and their names (src/MiniRegionNames.h). The
// drawn screens are the cases "map-..." and "oblast-..." of
// tests/test_screens.py.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_include \
//       tests/test_map_views.cpp -o /tmp/test_views
//   /tmp/test_views
#define USP_MINI_ALERT_MAP 1
#define USP_MINI_NEAREST 1
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "MiniAlertMapShapes.h"
#include "MiniAlertMapStore.h"
#include "MiniMapViews.h"
#include "MiniOblastOutline.h"
#include "MiniRegionNames.h"
#include "MiniRegionalTargets.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failed;
}

// ---- whose turn it is -------------------------------------------------------
static void testTurns() {
  constexpr uint8_t both = kMapViewUkraine | kMapViewOblast;
  MapViewTurn turn;
  uint32_t now = 0xFFFFF000u;   // millis() starts again during the test
  check("the first turn shows Ukraine", turn.update(now, true, both, 15) == kMapViewUkraine);
  check("it stays for the whole turn", turn.update(now + 14999, true, both, 15) == kMapViewUkraine);
  turn.update(now += 15000, false, both, 15);
  check("the next time the region comes", turn.update(now += 60000, true, both, 15) == kMapViewOblast);
  turn.update(now += 5000, false, both, 15);
  check("an alert in between counts as a turn", turn.update(now += 100, true, both, 15) == kMapViewUkraine);
  check("a map that stays on changes its view after the seconds per screen",
        turn.update(now += 15000, true, both, 15) == kMapViewOblast);

  bool same = true;
  for (int i = 0; i < 100; ++i, now += 7000)
    same = same && turn.update(now, i % 5 != 0, kMapViewUkraine, 15) == kMapViewUkraine &&
           turn.update(now, i % 5 != 0, kMapViewOblast, 15) == kMapViewOblast;
  check("one view alone never changes", same);
  check("the enlarged region is the chosen one, or the watched one",
        mapRegion(22, 31) == 22 && mapRegion(0, 31) == 31);
}

// The map in the rotation (src/MiniRotation.h), as MiniMode.cpp joins the two.
static void testTurnsInRotation() {
  constexpr uint8_t both = kMapViewUkraine | kMapViewOblast;
  constexpr uint16_t common = 15, screens = 1 | kAlertMapPageMask;
  constexpr uint8_t map = uint8_t(Page::AlertMap);
  ScreenPlan plan;
  check("without its own time the map takes the common one", mapViewSec(plan, common) == common);
  plan.seconds[uint8_t(Page::Time)] = 90;
  check("the time of another screen changes nothing", mapViewSec(plan, common) == common);
  plan.seconds[map] = 40;
  check("the map's own time comes first", mapViewSec(plan, common) == 40);

  // Counts the turns of the map, and the views that changed within a turn.
  const auto watch = [&](uint32_t seconds, int& turns, int& changes) {
    Rotation rotation;
    MapViewTurn view;
    bool before = false;
    uint8_t last = 0;
    turns = changes = 0;
    for (uint32_t now = 0; now < seconds * 1000; now += 100) {
      const bool shown =
          rotation.update(now, screens, common, false, ScreenAction::None, kDefaultScreenOrder, 0,
                          &plan) == Page::AlertMap;
      const uint8_t seen = view.update(now, shown, both, mapViewSec(plan, common));
      if (shown && !before) ++turns;
      if (shown && before && seen != last) ++changes;
      before = shown;
      last = seen;
    }
  };
  int turns, changes;
  watch(600, turns, changes);
  check("a longer time of its own does not change the view within a turn",
        turns >= 4 && changes == 0);
  plan.pinned = map;
  watch(600, turns, changes);
  check("a pinned map goes on changing its views", turns == 1 && changes >= 13);
}

// ---- kinds of threats -------------------------------------------------------
struct TextReader {
  const std::string& text;
  size_t at = 0;
  int next() { return at < text.size() ? (unsigned char)text[at++] : -1; }
};
static bool scan(const std::string& list, uint16_t own, AreaKinds* kinds, RegionalTargets& out) {
  TextReader reader{list};
  TargetScanner<TextReader> scanner(reader);
  RegionalChoice choice(own);
  choice.lat = 50.45f;
  choice.lon = 30.52f;
  choice.kinds = kinds;
  scanner.setChoice(choice);
  return scanner.parse(own, out);
}
static std::string target(const char* type, const char* region, const char* status = "active") {
  return std::string("{\"id\":\"t1\",\"type\":\"") + type + "\",\"region\":\"" + region +
         "\",\"lat\":50.1,\"lon\":31.2,\"status\":\"" + status + "\"}";
}
static const std::string kList =
    "{\"seq\":1,\"threats\":[" + target("uav", "Харківська область") + "," +
    target("ballistic", "Харківська область") + "," + target("kab", "Сумська область") + "," +
    target("missile", "м. Київ") + "," + target("uav", "Київська область") + "," +
    target("newkind", "Одеська область") + "," + target("uav", "Львівська область", "stale") + "," +
    target("missile", "Волинська область", "resolved") + "," + target("missile", "") + "," +
    target("uav", "Чорне море") + "]}";

static void testKinds() {
  AreaKinds kinds;
  RegionalTargets own;
  check("a target list is read", scan(kList, 31, &kinds, own));
  check("several kinds in one region", kinds.of(mapArea(22)) == (Drone | Ballistic));
  check("the city of Kyiv is not the Kyiv region",
        kinds.of(mapArea(31)) == Missile && kinds.of(mapArea(14)) == Drone);
  check("a kind the panel does not know is told as other", kinds.of(mapArea(18)) == Other);
  check("stale and closed targets give no sign",
        !kinds.of(mapArea(27)) && !kinds.of(mapArea(8)));
  int marked = 0;
  for (uint8_t area = 1; area <= kMapAreas; ++area) marked += kinds.of(area) != 0;
  check("a target without a region, or at sea, marks no region", marked == 5);
  check("ballistic missiles come first, unknown kinds last",
        threatAt(0) == Ballistic && threatAt(kThreatKinds - 1) == Other);
  uint8_t all = 0;
  for (int rank = 0; rank < kThreatKinds; ++rank) all |= threatAt(rank);
  check("every kind has a sign", all == (Drone | Missile | Ballistic | Mig | Other | Bomb));

  bool refused = true;
  for (size_t cut = 0; cut < kList.size(); ++cut)
    refused = refused && !scan(kList.substr(0, cut), 31, &kinds, own);
  check("a list that breaks off anywhere is refused", refused);
}

// What the panel knows about its own alert is the same with the signs.
static void testOwnTargetsUntouched() {
  bool same = true;
  for (unsigned region = 0; region < 10000; ++region) {
    if (!validRegion(uint16_t(region))) continue;
    AreaKinds kinds;
    RegionalTargets plain, marked;
    same = same && scan(kList, uint16_t(region), nullptr, plain) &&
           scan(kList, uint16_t(region), &kinds, marked) && plain.bits == marked.bits &&
           plain.total == marked.total && plain.matched == marked.matched &&
           plain.unplaced == marked.unplaced && plain.unplacedCount == marked.unplacedCount &&
           plain.nearest.kind == marked.nearest.kind && plain.nearest.km == marked.nearest.km;
  }
  check("the own region's targets are the same with and without the signs", same);
}

// ---- places of the targets in the enlarged region ---------------------------
struct Town { uint16_t region; float lat, lon; };
// Towns near the border of their region, in all parts of Ukraine.
static const Town kTowns[] = {
    {11, 48.6208f, 22.2879f}, {14, 51.2763f, 30.2219f}, {19, 49.0670f, 33.4204f},
    {15, 49.0481f, 33.2422f}, {16, 48.9049f, 38.4427f}, {28, 48.8656f, 38.1006f},
    {9, 47.5712f, 34.3964f},  {12, 47.4989f, 34.6574f}, {17, 46.6186f, 31.5394f},
    {18, 45.3517f, 28.8365f}, {9999, 45.3531f, 36.4743f}, {23, 46.1772f, 34.7989f},
    {27, 50.0819f, 25.1475f}, {21, 50.1078f, 25.7253f}, {20, 51.6765f, 33.9078f},
    {26, 48.2908f, 25.9345f}, {31, 50.4501f, 30.5234f}, {10, 50.9594f, 28.6386f}};
static bool insideAt(uint8_t area, int x, int y) {
  int16_t cross[kMaxCrossings];
  const int count = crossings(area, y, cross);
  bool in = false;
  for (int i = 0; i < count && cross[i] <= x; ++i) in = !in;
  return in;
}
static void testPlaces() {
  bool good = true;
  for (const Town& town : kTowns) {
    uint8_t x = 255, y = 255;
    const uint8_t area = mapArea(town.region);
    const bool ok = oblastPoint(area, town.lat, town.lon, x, y) && insideAt(area, x, y);
    if (!ok) std::printf("region %u: %u, %u\n", town.region, x, y);
    good = good && ok;
  }
  check("towns near a border are inside the outline of their region", good);
  bool room = true, outside = true;
  uint8_t x, y;
  for (uint8_t area = 1; area <= kMapAreas; ++area) {
    for (float lat = 44; lat < 53; lat += 0.05f)
      for (float lon = 21; lon < 41; lon += 0.05f)
        if (oblastPoint(area, lat, lon, x, y))
          room = room && x < kOblastWidth && y < kOblastHeight;
    outside = outside && !oblastPoint(area, 91, 181, x, y) && !oblastPoint(area, 0, 0, x, y) &&
              !oblastPoint(area, NAN, NAN, x, y) && !oblastPoint(area, 1e30f, -1e30f, x, y);
  }
  check("a place never leaves the room of the region", room);
  check("a place that is not in the region gives no point", outside);
}

static void testMarks() {
  OblastMarks marks;
  marks.add(Drone, 50, 50);
  marks.add(Drone, 55, 45);
  check("two drones close together share a sign", marks.count() == 1);
  marks.add(Missile, 50, 50);
  marks.add(Drone, 56, 50);
  check("another kind, or a drone farther away, gets its own",
        marks.count() == 3 && marks.at(0).kind == Missile);
  for (int i = 0; i < 40; ++i) marks.add(Drone, uint8_t(i * 6), 100);
  marks.add(Ballistic, 1, 1);
  marks.add(Other, 9, 9);
  check("with no room left the most dangerous ones stay",
        marks.count() == kOblastMarks && marks.at(0).kind == Ballistic &&
            marks.at(1).kind == Missile && marks.at(kOblastMarks - 1).kind == Drone);

  // From the bytes of the list: only the enlarged region gets marks.
  AreaKinds kinds(mapArea(14)), none, city(mapArea(31));
  RegionalTargets own;
  const std::string known = target("uav", "Київська область");
  const std::string areaOnly = "{\"areaOnly\":true," + known.substr(1);
  const std::string noPlace =
      "{\"type\":\"uav\",\"region\":\"Київська область\",\"lat\":null,\"lon\":null}";
  check("a list with places is read",
        scan("{\"threats\":[" + known + "," + areaOnly + "," + noPlace + "]}", 31, &kinds, own));
  check("a target with a place gets one mark", kinds.marks.count() == 1);
  scan("{\"threats\":[" + areaOnly + "," + noPlace + "]}", 31, &(kinds = AreaKinds(mapArea(14))), own);
  check("without a place it is only named", !kinds.marks.count() && kinds.of(mapArea(14)) == Drone);
  scan("{\"threats\":[" + known + "]}", 31, &none, own);
  scan("{\"threats\":[" + known + "]}", 31, &city, own);
  check("another region gets no marks", !none.marks.count() && !city.marks.count());
  AreaKinds moved(mapArea(14)), before(mapArea(14));
  moved.marks.add(Drone, 10, 10);
  before.marks.add(Drone, 20, 10);
  check("a target that moved is drawn again", !(moved == before));
}

static void testKindsStore() {
  MapKindsStore store;
  AreaKinds drone;
  drone.note(22, Drone);
  const uint32_t start = 0xFFFFFF00u;   // millis() starts again soon
  check("an empty store has nothing to show", !store.fresh(start));
  store.accept(drone, start);
  const uint32_t first = store.revision();
  store.accept(drone, start + 90000);
  check("the same kinds are younger, but not drawn again",
        store.revision() == first && store.ageMs(start + 90000) == 0);
  check("the kinds are shown for five minutes",
        store.fresh(start + 90000 + kMapKindsFreshMs - 1) &&
            !store.fresh(start + 90000 + kMapKindsFreshMs));
  store.tick(start + 90000 + kMapKindsFreshMs);
  check("old kinds are forgotten for good, and the screen draws again",
        !store.fresh(start + 90000) && store.revision() != first);
  store.accept(AreaKinds{}, 5);
  check("a list without targets is known, not missing", store.fresh(5) && !store.fresh(5)->of(1));
  check("the kinds outlive one failed request",
        2 * mapKindsDelay(false) < kMapKindsFreshMs);
  check("ten minutes when the server asks to slow down",
        mapKindsDelay(true) == 600000);
}

// ---- outlines and names -----------------------------------------------------
/** The points of the row `y` inside the region, and how often its border
 *  crosses the row. */
static int inside(uint8_t area, int y, int& most, bool& good) {
  int16_t cross[kMaxCrossings];
  const int count = crossings(area, y, cross);
  if (count > most) most = count;
  good = good && count % 2 == 0;
  int points = 0;
  for (int i = 0; i + 1 < count; i += 2) {
    good = good && cross[i] >= 0 && cross[i + 1] < kOblastWidth && cross[i] <= cross[i + 1];
    points += cross[i + 1] - cross[i];
  }
  return points;
}
static void testOutlines() {
  bool good = true, large = true;
  int most = 0;
  for (uint8_t area = 1; area <= kMapAreas; ++area) {
    int left = 999, right = 0, top = 999, bottom = 0;
    OutlineReader(area, 0, 0).sides([&](int x, int y, int, int) {
      if (x < left) left = x;
      if (x > right) right = x;
      if (y < top) top = y;
      if (y > bottom) bottom = y;
    });
    good = good && left >= 0 && right < kOblastWidth && top >= 0 && bottom < kOblastHeight;
    large = large && (right - left >= kOblastWidth - 6 || bottom - top >= kOblastHeight - 6);
    int points = 0;
    for (int y = 0; y < kOblastHeight; ++y) points += inside(area, y, most, good);
    large = large && points > 2500;
  }
  std::printf("the border crosses a row at most %d times\n", most);
  check("every outline is closed and stays in its room", good);
  check("every region fills its room in width or in height", large);
  check("no row has more crossings than the panel keeps", most < kMaxCrossings);
}
static void testSignPlaces() {
  bool apart = true;
  for (int a = 0; a < kMapAreas; ++a) {
    const int x = kSignPlaces[a * 2], y = kSignPlaces[a * 2 + 1];
    apart = apart && x >= 10 && x <= kMapWidth - 16 && y >= 5 && y <= kMapHeight - 6;
    for (int b = 0; b < a; ++b)
      apart = apart && (std::abs(x - kSignPlaces[b * 2]) >= 21 ||
                        std::abs(y - kSignPlaces[b * 2 + 1]) >= 11);
  }
  check("two signs of every region fit on the map without covering others", apart);
}
static void testNames() {
  std::set<std::string> seen;
  bool good = true;
  for (unsigned region = 1; region < 10000; ++region) {
    if (!validRegion(uint16_t(region))) continue;
    for (Language lang : {Language::Uk, Language::Ru, Language::En}) {
      char name[64];
      oblastName(uint16_t(region), lang, name, sizeof(name));
      good = good && name[0] && seen.insert(name).second;
    }
  }
  check("every region has a name of its own in three languages",
        good && seen.size() == 3u * kMapAreas);
  char name[64];
  oblastName(31, Language::En, name, sizeof(name));
  check("the city of Kyiv", !std::strcmp(name, "Kyiv city"));
  oblastName(28, Language::Ru, name, sizeof(name));
  check("Donetsk in Russian", !std::strcmp(name, "Донецкая область"));
  oblastName(9999, Language::En, name, sizeof(name));
  check("Crimea", !std::strcmp(name, "Crimea and Sevastopol"));
}

int main() {
  testTurns();
  testTurnsInRotation();
  testKinds();
  testOwnTargetsUntouched();
  testPlaces();
  testMarks();
  testKindsStore();
  testOutlines();
  testSignPlaces();
  testNames();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
