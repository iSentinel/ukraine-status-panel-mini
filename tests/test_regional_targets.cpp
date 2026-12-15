// Tries the NEPTUN target list reader (src/MiniRegionalTargets.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_regional_targets.cpp -o /tmp/test_targets
//   /tmp/test_targets
//
// Region 24 (Cherkasy) has one drone. Two missiles have no region yet: they
// must be counted as "unplaced" (kinds and number); a drone without a region
// and a guided bomb in another region must not. The missiles are then told
// apart by their "id" (a text or a number): a list where one missile got
// its region and another one appeared has a new missile, the same list read
// again has none.
//
// Targets that NEPTUN marks "stale" or "resolved" are counted nowhere.
//
// The nearest target (MiniNearest.h) is tried from Cherkasy: the closest
// target at a real point wins, with its distance, side of the horizon and
// whether its course leads to the place.
#define USP_MINI_NEAREST 1   // the panel builds switch it on with the target list
#include <cmath>
#include <cstdio>
#include <string>
#include "MiniRegionalTargets.h"
// Gives the parser one character after another, -1 at the end.
struct R{const char*t;size_t a=0;int next(){return t[a]?(unsigned char)t[a++]:-1;}};

// The owner's place in the checks: the centre of Cherkasy.
constexpr float kHomeLat=49.4444f, kHomeLon=32.0598f;

// Reads one list for region 24, seen from the place `lat`, `lon`; false
// when the list is not read.
static bool scanFrom(const char* list,uspmini::RegionalTargets& out,float lat,float lon) {
  R r{list};
  uspmini::TargetScanner<R> s(r);
  uspmini::RegionalChoice place(24);
  place.lat=lat;
  place.lon=lon;
  s.setChoice(place);
  return s.parse(24,out);
}
// The same, seen from Cherkasy.
static bool scan(const char* list,uspmini::RegionalTargets& out) {
  return scanFrom(list,out,kHomeLat,kHomeLon);
}

// Prints one check and gives 1 when it failed.
static int check(const char* name,bool ok) {
  std::printf("%-34s %s\n",name,ok?"PASS":"FAIL");
  return ok?0:1;
}

// Targets that NEPTUN no longer tracks are counted nowhere.
static int statusChecks() {
  uspmini::RegionalTargets t;
  int failed=0;
  // In region 24: a stale drone, a resolved missile and a live guided bomb.
  const bool ok=scan("{\"threats\":["
      "{\"type\":\"uav\",\"region\":\"Черкаська область\",\"status\":\"stale\"},"
      "{\"type\":\"missile\",\"region\":\"Черкаська область\",\"status\":\"resolved\"},"
      "{\"status\":\"active\",\"type\":\"kab\",\"region\":\"Черкаська область\"}]}",t);
  failed+=check("stale and resolved: not counted",
      ok&&t.bits==uspmini::Bomb&&t.total==3&&t.matched==1);
  failed+=check("resolved missile: not unplaced",
      scan("{\"threats\":[{\"type\":\"missile\",\"region\":\"\",\"status\":\"resolved\"}]}",t)&&
      t.unplacedCount==0&&t.unplaced==0);
  // A status the panel does not know, or one that is not a text, is live.
  failed+=check("unknown status: counted",
      scan("{\"threats\":[{\"type\":\"uav\",\"region\":\"Черкаська область\",\"status\":\"tracked\"},"
           "{\"type\":\"kab\",\"region\":\"Черкаська область\",\"status\":null}]}",t)&&
      t.bits==(uspmini::Drone|uspmini::Bomb));
  failed+=check("status given twice: refused",
      !scan("{\"threats\":[{\"type\":\"uav\",\"status\":\"stale\",\"status\":\"active\"}]}",t));
  return failed;
}

// True when `value` is within `margin` of `wanted`.
static bool about(float value,float wanted,float margin) {
  return std::fabs(value-wanted)<=margin;
}

// The arithmetic of MiniNearest.h on its own.
static int mathChecks() {
  using namespace uspmini;
  int failed=0;
  float n=0;
  failed+=check("long decimal read",decimalNumber("47.621784700965584",n)&&about(n,47.62178f,1e-4f));
  failed+=check("negative and whole numbers",
      decimalNumber("-0.25",n)&&n==-0.25f&&decimalNumber("42",n)&&n==42.0f);
  n=7;
  failed+=check("null, exponent: not a number",
      !decimalNumber("null",n)&&!decimalNumber("1e3",n)&&!decimalNumber("-",n)&&n==7.0f);
  failed+=check("0,0 and off the map: not a place",
      !validPoint(MapPoint{})&&!validPoint({0,0})&&!validPoint({95,30})&&validPoint({0,30}));
  // Cherkasy to Kyiv: 156.8 km to the north-west (316 degrees).
  float km=0,bearing=0;
  distanceAndBearing({kHomeLat,kHomeLon},{50.4501f,30.5234f},km,bearing);
  failed+=check("distance and direction",about(km,156.8f,0.5f)&&about(bearing,315.5f,1.0f));
  failed+=check("sides of the horizon",
      compassSide(0)==0&&compassSide(22.4f)==0&&compassSide(22.6f)==1&&compassSide(90)==2&&
      compassSide(337.4f)==7&&compassSide(337.6f)==0&&compassSide(359.9f)==0);
  failed+=check("angle between courses",
      about(courseGap(350,10),20,0.01f)&&about(courseGap(10,350),20,0.01f)&&
      about(courseGap(0,180),180,0.01f)&&about(courseGap(725,5),0,0.01f));
  return failed;
}

// One target at `place` (the text of its "lat"/"lon"/"heading" fields and
// any others) in a list of its own.
static std::string one(const std::string& place) {
  return "{\"threats\":[{\"type\":\"uav\",\"region\":\"Київська область\","+place+"}]}";
}

// Which target is the nearest one and what is told about it.
static int nearestChecks() {
  using namespace uspmini;
  RegionalTargets t;
  int failed=0;
  // 39.5 km to the north flying south, and a missile 100 km to the south-west.
  const char* two="{\"threats\":["
      "{\"type\":\"missile\",\"lat\":48.80,\"lon\":31.10,\"heading\":null},"
      "{\"type\":\"uav\",\"lat\":49.80,\"lon\":32.0598,\"heading\":180}]}";
  failed+=check("closest target kept",scan(two,t)&&t.nearest.kind==Drone&&t.nearest.km==40&&
      t.nearest.side==0&&t.nearest.approaching);
  // The same drone flying east passes by; without a course nothing is claimed.
  failed+=check("flying past: not approaching",
      scan(one("\"lat\":49.80,\"lon\":32.0598,\"heading\":90").c_str(),t)&&
      t.nearest.km==40&&!t.nearest.approaching);
  failed+=check("course 44 degrees off: approaching",
      scan(one("\"lat\":49.80,\"lon\":32.0598,\"heading\":224.0").c_str(),t)&&t.nearest.approaching);
  failed+=check("course 46 degrees off: not approaching",
      scan(one("\"lat\":49.80,\"lon\":32.0598,\"heading\":226").c_str(),t)&&!t.nearest.approaching);
  failed+=check("no course: not approaching",
      scan(one("\"lat\":48.80,\"lon\":31.10,\"heading\":null").c_str(),t)&&
      t.nearest.km==100&&t.nearest.side==5&&!t.nearest.approaching);
  // Targets that must not be measured: only a region, closed, no place.
  failed+=check("area only: no distance",
      scan(one("\"lat\":49.5,\"lon\":32.1,\"areaOnly\":true").c_str(),t)&&!t.nearest.kind);
  failed+=check("stale: no distance",
      scan(one("\"lat\":49.5,\"lon\":32.1,\"status\":\"stale\"").c_str(),t)&&!t.nearest.kind);
  failed+=check("no place, or null: no distance",
      scan(one("\"heading\":10").c_str(),t)&&!t.nearest.kind&&
      scan(one("\"lat\":null,\"lon\":32.1").c_str(),t)&&!t.nearest.kind);
  failed+=check("farther than 300 km: not shown",   // Odesa, 344 km
      scan(one("\"lat\":46.4825,\"lon\":30.7233").c_str(),t)&&!t.nearest.kind);
  failed+=check("place of the owner not set: none",
      scanFrom(two,t,91,181)&&!t.nearest.kind&&scanFrom(two,t,0,0)&&!t.nearest.kind);
  failed+=check("lat given twice: refused",!scan(one("\"lat\":49.5,\"lat\":49.6,\"lon\":32").c_str(),t));
  return failed;
}

// A target copied from the real NEPTUN list (14.12.2026), in the order of
// its fields. The points of its "trail" pass right over the place but are
// not the place of the target: Marhanets is 274 km to the south-east.
static int realTargetCheck() {
  const char* list="{\"epoch\":\"rt-821130a1\",\"seq\":323400,"
      "\"serverTime\":\"2026-12-14T12:25:55.989Z\",\"threats\":[{\"id\":\"trk_00445436\","
      "\"type\":\"fpv\",\"title\":\"FPV-дрон\",\"region\":\"Дніпропетровська область\","
      "\"district\":\"\",\"locality\":\"Марганець\",\"lat\":47.621784700965584,"
      "\"lon\":34.558067494330686,\"heading\":68.541,\"confidenceLevel\":\"high\","
      "\"sourceCount\":1,\"updatedAt\":\"2026-12-14T12:23:52Z\","
      "\"explanationShort\":\"FPV-дрон — Марганець, Дніпропетровська область. Підтверджень: 1.\","
      "\"status\":\"active\",\"confirmedAt\":\"2026-12-14T12:23:52Z\",\"uncertaintyKm\":6,"
      "\"positionQuality\":\"confirmed\",\"trail\":[{\"lat\":49.4444,\"lon\":32.0598,"
      "\"t\":\"2026-12-14T11:49:26Z\"},{\"lat\":49.45,\"lon\":32.06,\"t\":\"2026-12-14T12:08:00Z\"}],"
      "\"lifecycle\":\"confirmed\",\"displayConfidence\":\"high\"}]}";
  uspmini::RegionalTargets t;
  const bool ok=scan(list,t);
  return check("real target: own place, not its trail",ok&&t.total==1&&
      t.nearest.kind==uspmini::Drone&&t.nearest.km==274&&t.nearest.side==3&&
      !t.nearest.approaching);
}

int main(){
  const char* first="{\"threats\":[{\"id\":\"a1\",\"type\":\"uav\",\"region\":\"Черкаська область\"},"
      "{\"id\":\"m1\",\"type\":\"missile\",\"region\":\"\"},{\"id\":7,\"type\":\"ballistic\",\"region\":\"\"},"
      "{\"type\":\"uav\",\"region\":\"\"},{\"type\":\"kab\",\"region\":\"Донецька область\"}]}";
  // m1 got its region, m2 is new: still two missiles without a region.
  const char* second="{\"threats\":[{\"id\":\"m1\",\"type\":\"missile\",\"region\":\"Київська область\"},"
      "{\"id\":7,\"type\":\"ballistic\",\"region\":\"\"},{\"id\":\"m2\",\"type\":\"missile\",\"region\":null}]}";
  uspmini::RegionalTargets a,b,c,none;
  int failed=0;
  const bool ok=scan(first,a);
  failed+=check("first list read",ok&&a.bits==uspmini::Drone);
  failed+=check("unplaced kinds and number",
      a.unplaced==(uspmini::Missile|uspmini::Ballistic)&&a.unplacedCount==2);
  failed+=check("number id kept",a.unplacedIds[1]==uspmini::idPrint("7"));
  failed+=check("new list has unplaced",uspmini::newUnplaced(a,none));
  failed+=check("same list: nothing new",!uspmini::newUnplaced(a,a));
  failed+=check("second list read",scan(second,b)&&b.unplacedCount==2);
  failed+=check("one placed, one new: new",uspmini::newUnplaced(b,a));
  failed+=check("second list again: nothing new",scan(second,c)&&!uspmini::newUnplaced(c,b));
  failed+=check("fewer: nothing new",!uspmini::newUnplaced(none,a));
  // Broken lists fail as a whole: a field twice, a bad number, bad JSON.
  failed+=check("type given twice: refused",
      !scan("{\"threats\":[{\"type\":\"uav\",\"type\":\"kab\",\"region\":\"\"}]}",c));
  failed+=check("bad number id: refused",
      !scan("{\"threats\":[{\"id\":07,\"type\":\"uav\",\"region\":\"\"}]}",c));
  failed+=check("unmatched bracket: refused",
      !scan("{\"threats\":[{\"type\":\"uav\",\"x\":[1}]}",c));
  failed+=check("extra field with nested value: read",
      scan("{\"threats\":[{\"type\":\"uav\",\"x\":{\"a\":[1,true]},\"region\":\"\"}],\"meta\":{}}",c));
  // A missile with a region name too long to keep is placed, not unplaced.
  const std::string longRegion="{\"threats\":[{\"type\":\"missile\",\"region\":\""+
      std::string(80,'r')+"\"}]}";
  failed+=check("long region name: not unplaced",
      scan(longRegion.c_str(),c)&&c.unplacedCount==0&&c.total==1);
  return failed+statusChecks()+mathChecks()+nearestChecks()+realTargetCheck();
}
