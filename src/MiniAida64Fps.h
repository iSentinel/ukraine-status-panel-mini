#pragma once
#include "MiniAida64Stream.h"
#include <string.h>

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
      const uint32_t gap = elapsed / 1000;
      if (gap >= kCount) clear();
      else if (gap > 1) pushMissing(uint8_t(gap - 1));
    }
    push(uint16_t((sample.values[7] + 50) / 100));
    last_ = now;
  }
  uint32_t lastSampleMs() const { return last_; }
  uint8_t count() const { return count_; }
  uint16_t at(uint8_t i) const {
    if (i >= count_) return kMissing;
    const unsigned index = next_ + kCount - count_ + i;
    return values_[index >= kCount ? index - kCount : index];
  }
 private:
  void pushMissing(uint8_t n) {
    const uint8_t room = kCount - next_;
    const uint8_t first = n < room ? n : room;
    memset(values_ + next_, 0xff, first * sizeof(uint16_t));
    const uint8_t rest = n - first;
    if (rest) memset(values_, 0xff, rest * sizeof(uint16_t));
    next_ = n >= room ? rest : next_ + n;
    const unsigned total = count_ + n;
    count_ = total < kCount ? total : kCount;
  }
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
