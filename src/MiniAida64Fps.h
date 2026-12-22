#pragma once
#include "MiniAida64Stream.h"

namespace uspmini {
// One reading per second, no allocation or flash writes. Missing readings
// break the graph instead of being mistaken for zero FPS.
class Aida64FpsHistory {
 public:
  static constexpr uint8_t kCount = 60;
  static constexpr uint16_t kMissing = UINT16_MAX;
  void clear() { count_ = next_ = 0; }
  void update(uint32_t now, const Aida64Sample& sample) {
    if (!(sample.valid & 128) || sample.values[7] <= 0) {
      clear();
      return;
    }
    if (count_) {
      const uint32_t elapsed = now - last_;
      if (elapsed < 1000) return;
      if (elapsed >= kCount * 1000u) {
        clear();
      } else {
        // Keep the original second boundaries despite variable delivery times.
        last_ += 1000;
        while (now - last_ >= 1000) {
          push(kMissing);
          last_ += 1000;
        }
      }
    }
    if (!count_) last_ = now;
    push(uint16_t((sample.values[7] + 50) / 100));
  }
  // Start of the latest occupied second, used as a redraw stamp.
  uint32_t lastSampleMs() const { return last_; }
  uint8_t count() const { return count_; }
  uint16_t at(uint8_t i) const {
    if (i >= count_) return kMissing;
    const unsigned index = next_ + kCount - count_ + i;
    return values_[index >= kCount ? index - kCount : index];
  }
 private:
  void push(uint16_t value) {
    values_[next_] = value;
    if (++next_ == kCount) next_ = 0;
    if (count_ < kCount) ++count_;
  }
  // push() initializes each slot before at() can expose it.
  uint16_t values_[kCount];
  uint32_t last_ = 0;
  uint8_t count_ = 0, next_ = 0;
};
static_assert(sizeof(Aida64FpsHistory) <= 128, "FPS history budget");
}
