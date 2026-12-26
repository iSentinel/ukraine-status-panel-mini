// LoaderNetworks.h — choose the Wi-Fi networks for the list on the page.
//
// In a block of flats a search finds many networks, in no useful order, and
// a home with several access points has one name several times. The page
// gets each name once, the strongest first. No Arduino code here, so the
// choice is also tried on a computer: tests/test_loader_networks.cpp.
#pragma once
#include <stdint.h>

namespace loader {

// Write the numbers of the chosen networks to `chosen`, at most `most` of
// them, and return how many there are. nameOf(i) and strengthOf(i) describe
// network i of `count`. Hidden networks have an empty name and are left out.
template <typename NameOf, typename StrengthOf>
uint8_t chooseNetworks(int count, NameOf nameOf, StrengthOf strengthOf,
                       uint8_t* chosen, uint8_t most) {
  uint8_t have = 0;
  const auto isNew = [&](int i) {
    const auto name = nameOf(i);
    if (!name.length()) return false;
    for (uint8_t k = 0; k < have; k++)
      if (nameOf(chosen[k]) == name) return false;
    return true;
  };
  while (have < most) {
    int best = -1;   // the strongest network whose name is not chosen yet
    for (int i = 0; i < count; i++)
      if ((best < 0 || strengthOf(i) > strengthOf(best)) && isNew(i)) best = i;
    if (best < 0) break;
    chosen[have++] = uint8_t(best);
  }
  return have;
}

}  // namespace loader
