// A build without the Formula 1 screen (-D USP_MINI_SPORTS=0, the
// main SDC2 and C2 builds): the local API does not know the name
// "sports" and the running panel leaves the screen out, but a saved sports
// bit is kept, so the owner's choice comes back after an update to a build
// that has the screen.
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
  assert(savedScreens(kSportsPageMask | kTimePageMask) ==
         (kSportsPageMask | kTimePageMask));
  // The running panel leaves the screen out; with nothing else it shows
  // the clock.
  assert(visibleScreens(kSportsPageMask | kWeatherPageMask) == kWeatherPageMask);
  assert(visibleScreens(kSportsPageMask) == kTimePageMask);
  assert(kOrderSize == 15 && screenId(kDefaultScreenOrder, 12) == 12);
  std::puts("PASS: no sports build: name unknown, screen hidden, saved bit and order slot kept");
}
