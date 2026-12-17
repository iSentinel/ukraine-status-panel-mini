// A build without the Formula 1 screen (-D USP_MINI_SPORTS=0, the full
// SDC2, C2 and NM-TV builds): the local API does not know the name
// "sports", but a saved sports bit is kept, so the owner's choice comes
// back after an update to a build that has the screen.
// test_screen_order.cpp checks the same with the screen built in.
#define USP_MINI_SPORTS 0
#include <cassert>
#include <cstdio>
#include "MiniRotation.h"

int main() {
  using namespace uspmini;
  Page page = Page::Time;
  // The name is unknown, so /api/screen?page=sports is refused.
  assert(!pageByName("sports", page));
  assert(page == Page::Time);
  // Other names still work.
  assert(pageByName("fuel", page) && page == Page::Fuel);
  assert(pageByName("world", page) && page == Page::World);
  // The bit and the id stay as they are in the saved settings.
  assert(visibleScreens(kSportsPageMask | kTimePageMask) ==
         (kSportsPageMask | kTimePageMask));
  assert(kOrderSize == 12 && screenId(kDefaultScreenOrder, 11) == 12);
  std::puts("PASS: no sports build: name unknown, saved bit and order slot kept");
}
