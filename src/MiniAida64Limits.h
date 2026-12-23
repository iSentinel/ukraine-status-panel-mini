#pragma once
#include <stdint.h>

namespace uspmini {

// The readings of the PC screen that change colour: a load in percent
// (CPU, GPU and memory share one pair of limits) and three temperatures
// in degrees Celsius.
enum AidaLimit : uint8_t {
  kAidaLimitLoad, kAidaLimitCpu, kAidaLimitGpu, kAidaLimitDrive, kAidaLimitCount
};

// From `warn` a reading is drawn yellow, from `high` red. The owner can
// change the limits on the AIDA64 tab; these are the values of a new
// configuration.
struct Aida64Limits {
  uint8_t warn[kAidaLimitCount] = {70, 70, 75, 55};
  uint8_t high[kAidaLimitCount] = {90, 85, 88, 70};
};

// Largest limit that can be set: 100 for a load, 150 for a temperature.
constexpr uint8_t aidaLimitMax(unsigned kind) { return kind == kAidaLimitLoad ? 100 : 150; }

// True when a pair of limits can be used: 1 <= warn < high <= the largest.
constexpr bool aidaLimitsValid(unsigned kind, int warn, int high) {
  return warn >= 1 && warn < high && high <= aidaLimitMax(kind);
}

// 0 for a usual value, 1 from the yellow limit, 2 from the red one.
inline unsigned aidaLevel(const Aida64Limits& limits, AidaLimit kind, int value) {
  return value >= limits.high[kind] ? 2 : value >= limits.warn[kind] ? 1 : 0;
}

}  // namespace uspmini
