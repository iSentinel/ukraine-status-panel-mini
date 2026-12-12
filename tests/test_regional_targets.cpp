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
#include <cstdio>
#include <string>
#include "MiniRegionalTargets.h"
// Gives the parser one character after another, -1 at the end.
struct R{const char*t;size_t a=0;int next(){return t[a]?(unsigned char)t[a++]:-1;}};

// Reads one list for region 24; false when the list is not read.
static bool scan(const char* list,uspmini::RegionalTargets& out) {
  R r{list};
  uspmini::TargetScanner<R> s(r);
  return s.parse(24,out);
}

// Prints one check and gives 1 when it failed.
static int check(const char* name,bool ok) {
  std::printf("%-34s %s\n",name,ok?"PASS":"FAIL");
  return ok?0:1;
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
  return failed;
}
