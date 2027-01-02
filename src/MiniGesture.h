#pragma once
// Gestures of a real touch screen (the 480 x 480 AMOLED board).
//
// The touch chip only says "a finger is at x, y" or "no finger". This file
// turns these samples into gestures: a tap, a swipe to a side, a pull from
// the upper edge (the curtain) or from the lower edge (all screens).
//
// Pure rules: no drawing and no hardware, so tests/test_gesture.cpp can try
// them on a computer. The one touch button of the older boards has its own
// rules in MiniTouch.h.
#include <stdint.h>

namespace uspmini {
enum class Gesture : uint8_t { None, Tap, Left, Right, Up, Down, PullTop, PullBottom };

/** A finished gesture; for a tap, its place. */
struct GestureEvent { Gesture kind; int16_t x, y; };
/** Where the finger is now, and how far it has pulled from the upper edge. */
struct FingerNow { bool down; int16_t x, y, pulledTop; };

class GesturePolicy {
 public:
  /** @param size width and height of the square screen, in points */
  explicit GesturePolicy(int16_t size) : size_(size) {}

  /**
   * Give one sample of the touch chip.
   *
   * @param now  time in ms; may pass its largest value and start again
   * @param down true while a finger is on the glass
   * @param x,y  place of the finger; not used when `down` is false
   * @return the finished gesture, once, after the finger has left the glass
   */
  Gesture sample(uint32_t now, bool down, int16_t x, int16_t y) {
    // Nobody looked at the screen for a while: the way of the finger is unknown.
    if (touching_ && uint32_t(now - seen_) > kLostMs) touching_ = false;
    if (down) {
      if (!touching_) { touching_ = true; began_ = now; startX_ = x; startY_ = y; }
      seen_ = now; x_ = x; y_ = y;
      return Gesture::None;
    }
    // The chip can miss a finger for a moment, so wait before it counts as gone.
    if (!touching_ || uint32_t(now - seen_) < kReleaseMs) return Gesture::None;
    touching_ = false;
    return finished();
  }

  /** True while a finger is on the glass. */
  bool touching() const { return touching_; }
  /** Last place of the finger; after a Tap, the place of the tap. */
  int16_t x() const { return x_; }
  int16_t y() const { return y_; }
  /** How far the finger has pulled from the upper edge, 0 when it does not. */
  int16_t pulledTop() const {
    return touching_ && startY_ < kEdge && y_ > startY_ ? int16_t(y_ - startY_) : int16_t(0);
  }

 private:
  static constexpr int16_t kEdge = 48;       // a pull starts this close to an edge
  static constexpr int16_t kTapMove = 20;    // a tap may move this much
  static constexpr int16_t kSwipeMove = 70;  // a swipe moves at least this much
  static constexpr uint32_t kReleaseMs = 60;
  static constexpr uint32_t kLostMs = 250;
  static constexpr uint32_t kTapMs = 600;
  static constexpr uint32_t kSwipeMs = 1500;

  static int16_t length(int16_t way) { return way < 0 ? int16_t(-way) : way; }

  Gesture finished() const {
    const int16_t dx = int16_t(x_ - startX_), dy = int16_t(y_ - startY_);
    const int16_t wide = length(dx), high = length(dy);
    const uint32_t held = uint32_t(seen_ - began_);
    if (wide <= kTapMove && high <= kTapMove) return held <= kTapMs ? Gesture::Tap : Gesture::None;
    const bool sideways = wide >= 2 * high, upright = high >= 2 * wide;
    // The curtain follows the finger, so a pull may be slow.
    if (upright && high >= kSwipeMove && dy > 0 && startY_ < kEdge) return Gesture::PullTop;
    if (upright && high >= kSwipeMove && dy < 0 && startY_ >= size_ - kEdge) return Gesture::PullBottom;
    if (held > kSwipeMs) return Gesture::None;
    if (sideways && wide >= kSwipeMove) return dx < 0 ? Gesture::Left : Gesture::Right;
    if (upright && high >= kSwipeMove) return dy < 0 ? Gesture::Up : Gesture::Down;
    return Gesture::None;
  }

  int16_t size_;
  uint32_t began_ = 0, seen_ = 0;
  int16_t startX_ = 0, startY_ = 0, x_ = 0, y_ = 0;
  bool touching_ = false;
};
}  // namespace uspmini
