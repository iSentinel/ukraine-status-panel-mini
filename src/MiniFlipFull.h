#pragma once
// The clock on the full 480 x 480 screen: two large flip cards side by side,
// the hours and the minutes, and, when wanted, a small one below for the
// seconds. A card whose number changes turns: its upper half falls down, throws a shadow
// and springs back a little.
//
// The smaller flip clock of the 240 x 240 panels is in MiniFlipClock.h.
//
// This file only mixes two finished pictures of a card, the old and the new
// one, into the frame in memory. It needs no display, so the rules can be
// tried on a computer: tests/test_flip_full.cpp.
#include <math.h>
#include <stdint.h>

namespace uspmini {
/** Place of a card on the screen, radius of its corners, all in points. */
struct FlipPlace { int16_t x, y, width, height, radius; };

enum : uint8_t { kFlipHours, kFlipMinutes, kFlipSeconds };
/** Place of a card; `seconds`: the seconds are shown too. */
constexpr FlipPlace flipPlace(uint8_t card, bool seconds) {
  if (card == kFlipSeconds) return {180, 350, 120, 104, 18};
  const int16_t x = card == kFlipHours ? 14 : 244;
  return seconds ? FlipPlace{x, 40, 222, 296, 34} : FlipPlace{x, 46, 222, 388, 34};
}
constexpr uint32_t kFlipFullMs = 520;   // one turn; must end before the next second
constexpr int kFlipWiden = 16;          // the free edge comes nearer: wider by this, both sides together

/**
 * Angle of the falling half, 0 (stands above) to 180 degrees (lies below).
 * It falls faster and faster, then springs back once by a few degrees.
 */
inline float flipAngle(uint32_t ms) {
  if (ms >= kFlipFullMs) return 180;
  const float part = float(ms) / kFlipFullMs;
  if (part < .72f) return 180 * (part / .72f) * (part / .72f);
  const float back = (part - .72f) / .28f;
  return 180 - 11 * sinf(float(M_PI) * back) * (1 - back);
}

/** A colour of 5-6-5 bits made darker; `light` is 0 (black) to 256 (same). */
inline uint16_t flipShade(uint16_t color, uint32_t light) {
  const uint32_t r = (color >> 11) * light >> 8, g = (color >> 5 & 63) * light >> 8;
  return uint16_t(r << 11 | g << 5 | (color & 31) * light >> 8);
}

/** Draws one card into a frame. The pictures have no space between rows. */
class FlipPainter {
 public:
  /**
   * @param frame first point of the frame, `stride` points in a row; the
   *              frame must have kFlipWiden / 2 points on both sides of the card
   */
  FlipPainter(uint16_t* frame, int stride, const FlipPlace& place)
      : frame_(frame), stride_(stride), at_(place), half_(place.height / 2) {}

  /** The card `ms` after its turn began. When it does not turn, give
   *  kFlipFullMs and the same picture twice. */
  void draw(const uint16_t* before, const uint16_t* after, uint32_t ms) {
    clear();
    const float angle = flipAngle(ms), turn = angle * float(M_PI) / 180;
    const bool still = angle >= 180, falling = angle < 90;
    const float side = still ? 0 : sinf(turn);          // 1: seen from its edge
    // The new number appears out of the shadow of the falling half ...
    copy(after, 0, still ? 256 : light(.45f + .55f * (falling ? angle / 90 : 1)));
    // ... and the old one below gets dark before it is covered.
    copy(still ? after : before, half_, angle > 45 ? light(1 - .5f * side) : 256);
    if (!still) leaf(falling ? before : after, falling, fabsf(cosf(turn)), side);
    hinge();
  }

 private:
  static constexpr int kHinge = 3;   // dark rows between the halves

  static uint32_t light(float share) { return uint32_t(share * 256 + .5f); }

  uint16_t* row(int y) { return frame_ + (at_.y + y) * stride_ + at_.x; }

  // Points that the round corner leaves out at the ends of row `y`.
  int corner(int y) const {
    const int edge = y < half_ ? y : at_.height - 1 - y;
    if (edge >= at_.radius) return 0;
    const float up = at_.radius - edge - .5f;
    return at_.radius - int(sqrtf(float(at_.radius * at_.radius) - up * up));
  }

  void clear() {
    for (int y = 0; y < at_.height; ++y) {
      uint16_t* out = row(y) - kFlipWiden / 2;
      for (int x = 0; x < at_.width + kFlipWiden; ++x) out[x] = 0;
    }
  }

  // Copy the upper half (from row 0) or the lower half (from row half_).
  void copy(const uint16_t* picture, int from, uint32_t light) {
    const int end = from ? at_.height : half_;
    for (int y = from; y < end; ++y) {
      const uint16_t* in = picture + y * at_.width;
      uint16_t* out = row(y);
      for (int x = corner(y); x < at_.width - corner(y); ++x) out[x] = flipShade(in[x], light);
    }
  }

  // The moving half. `flat` is how much of its height is seen (0 to 1).
  void leaf(const uint16_t* picture, bool upper, float flat, float side) {
    const int full = upper ? half_ : at_.height - half_;
    const int high = int(full * flat + .5f);
    const float widen = kFlipWiden * side / at_.width;
    const uint32_t dim = light(1 - .55f * side);
    for (int d = 0; d < high; ++d) {                    // d: rows away from the hinge
      const float t = (d + .5f) / high, wide = 1 + widen * t;
      int source = int(full * (1 + widen) * t / wide);  // rows far away look closer together
      if (source >= full) source = full - 1;
      const int y = upper ? half_ - 1 - source : half_ + source;
      leafRow(picture + y * at_.width, row(upper ? half_ - 1 - d : half_ + d), corner(y), wide, dim);
    }
  }

  void leafRow(const uint16_t* in, uint16_t* out, int left, float wide, uint32_t dim) {
    const int reach = int((at_.width / 2 - left) * wide);
    const uint32_t step = uint32_t(65536 / wide);       // 16 bits after the point
    const int middle = at_.width / 2;
    uint32_t from = (uint32_t(middle) << 16) - uint32_t(reach) * step;
    for (int x = middle - reach; x < middle + reach; ++x, from += step) {
      out[x] = flipShade(in[from >> 16], dim);
    }
  }

  void hinge() {
    for (int y = half_ - kHinge / 2; y <= half_ + kHinge / 2; ++y) {
      uint16_t* out = row(y) - kFlipWiden / 2;
      for (int x = 0; x < at_.width + kFlipWiden; ++x) out[x] = 0;
    }
  }

  uint16_t* frame_;
  int stride_;
  FlipPlace at_;
  int half_;
};
}  // namespace uspmini
