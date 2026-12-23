#pragma once

#include <stdint.h>

namespace uspmini {

// Only invalidate the views that display the changed data.
class WeatherRevisions {
public:
  constexpr WeatherRevisions(uint32_t primary = 0, uint32_t secondary = 0)
      : primary_(primary), secondary_(secondary) {}
  void primaryChanged() { ++primary_; }
  void secondaryChanged() { ++secondary_; }
  uint32_t all() const { return primary_ + secondary_; }
  uint32_t forView(bool second, bool combined) const {
    return combined ? all() : second ? secondary_ : primary_;
  }

private:
  uint32_t primary_ = 0;
  uint32_t secondary_ = 0;
};

}  // namespace uspmini
