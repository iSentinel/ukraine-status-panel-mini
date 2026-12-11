// Tries the NEPTUN target list reader (src/MiniRegionalTargets.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_regional_targets.cpp -o /tmp/test_targets
//   /tmp/test_targets
//
// Region 24 (Cherkasy) has one drone. Two missiles have no region yet: they
// must be counted as "unplaced" (kinds and number); a drone without a region
// and a guided bomb in another region must not.
#include <cstdio>
#include "MiniRegionalTargets.h"
// Gives the parser one character after another, -1 at the end.
struct R{const char*t;size_t a=0;int next(){return t[a]?(unsigned char)t[a++]:-1;}};
int main(){
  R r{"{\"threats\":[{\"type\":\"uav\",\"region\":\"Черкаська область\"},{\"type\":\"missile\",\"region\":\"\"},{\"type\":\"ballistic\",\"region\":\"\"},{\"type\":\"uav\",\"region\":\"\"},{\"type\":\"kab\",\"region\":\"Донецька область\"}]}"};
  uspmini::TargetScanner<R> s(r); uspmini::RegionalTargets o;
  bool ok=s.parse(24,o); std::printf("ok %d bits %u unplaced %u count %u\n",ok,o.bits,o.unplaced,o.unplacedCount);
  return !(ok&&o.bits==uspmini::Drone&&o.unplaced==(uspmini::Missile|uspmini::Ballistic)&&o.unplacedCount==2);
}
