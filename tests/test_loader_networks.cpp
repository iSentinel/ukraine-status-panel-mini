// Which Wi-Fi networks the loader's page offers (LoaderNetworks.h). The
// first check is the fault seen on the Ultra: with more networks around than
// the list holds, the nearest one was missing because it was found late.
//
// Build: g++ -std=c++17 -I src tests/test_loader_networks.cpp
#include <cstdio>
#include <string>
#include <vector>

#include "loader/LoaderNetworks.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

struct Found {
  std::string name;
  int strength;
};
using Names = std::vector<std::string>;

// The chosen names for these networks, at most `most` (up to 20).
static Names choose(const std::vector<Found>& found, int count, uint8_t most) {
  uint8_t chosen[20];
  const uint8_t have = loader::chooseNetworks(
      count, [&](int i) { return found[i].name; }, [&](int i) { return found[i].strength; },
      chosen, most);
  Names names;
  for (uint8_t k = 0; k < have; k++) names.push_back(found[chosen[k]].name);
  return names;
}
static Names choose(const std::vector<Found>& found, uint8_t most) {
  return choose(found, int(found.size()), most);
}

int main() {
  std::vector<Found> many;
  for (int i = 0; i < 30; i++) many.push_back({"Neighbour " + std::to_string(i), -90 + i % 5});
  many.push_back({"Home", -40});
  const Names twenty = choose(many, 20);
  check("a near network found last is in a full list", twenty.size() == 20 && twenty[0] == "Home");

  const std::vector<Found> few = {
      {"Far", -85}, {"Home", -70}, {"", -30}, {"Same", -60}, {"Home", -50}, {"Alike", -60}};
  check("strongest first, each name once, hidden left out",
        choose(few, 20) == Names{"Home", "Same", "Alike", "Far"});
  check("repeated names take no place in the list", choose(few, 2) == Names{"Home", "Same"});
  check("nothing found", choose({}, 20).empty());
  check("the search failed (a number below zero)", choose(few, -2, 20).empty());
  return failed ? 1 : 0;
}
