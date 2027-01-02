// Gestures of the touch screen: tap, swipes, pulls from the edges, lost samples.
#include "MiniGesture.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

// Move a finger in a straight line, take it away, and return the gesture.
static Gesture move(GesturePolicy& p, uint32_t& now, int x1, int y1, int x2, int y2, int ms) {
  for (int t = 0; t <= ms; t += 20) {
    assert(p.sample(now, true, int16_t(x1 + (x2 - x1) * t / ms), int16_t(y1 + (y2 - y1) * t / ms)) ==
           Gesture::None);
    now += 20;
  }
  Gesture found = Gesture::None;
  for (int i = 0; i < 10; ++i, now += 20) {
    const Gesture g = p.sample(now, false, 0, 0);
    if (g != Gesture::None) { assert(found == Gesture::None); found = g; }
  }
  assert(!p.touching());
  return found;
}

int main() {
  GesturePolicy p(480);
  uint32_t now = 0xFFFFFF00u;   // the time starts again during the first gestures
  assert(move(p, now, 200, 200, 204, 203, 100) == Gesture::Tap);
  assert(p.x() == 204 && p.y() == 203);
  assert(move(p, now, 200, 200, 200, 200, 1000) == Gesture::None);   // held too long for a tap
  assert(move(p, now, 400, 240, 100, 250, 200) == Gesture::Left);
  assert(move(p, now, 100, 240, 400, 230, 200) == Gesture::Right);
  assert(move(p, now, 240, 400, 240, 200, 200) == Gesture::Up);
  assert(move(p, now, 240, 100, 240, 300, 200) == Gesture::Down);
  assert(move(p, now, 240, 10, 240, 300, 200) == Gesture::PullTop);
  assert(move(p, now, 240, 10, 240, 300, 3000) == Gesture::PullTop);   // slowly is fine
  assert(move(p, now, 240, 470, 240, 200, 200) == Gesture::PullBottom);
  assert(move(p, now, 100, 100, 300, 300, 200) == Gesture::None);      // a slope is no gesture
  assert(move(p, now, 200, 200, 240, 200, 200) == Gesture::None);      // too short
  assert(move(p, now, 10, 20, 300, 20, 200) == Gesture::Right);        // along the upper edge

  // The curtain follows the finger.
  p.sample(now, true, 240, 10);
  p.sample(now += 20, true, 240, 150);
  assert(p.touching() && p.pulledTop() == 140);
  // One missed sample does not end the gesture.
  assert(p.sample(now += 20, false, 0, 0) == Gesture::None && p.touching());
  p.sample(now += 20, true, 240, 200);
  assert(p.pulledTop() == 190);
  // After a long gap the old gesture is forgotten.
  assert(p.sample(now += 1000, false, 0, 0) == Gesture::None && !p.touching());
  assert(p.pulledTop() == 0);
  std::puts("PASS: tap, swipes, pulls, rollover, missed samples and gaps");
}
