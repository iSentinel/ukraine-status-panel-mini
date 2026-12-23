#pragma once
#include "MiniAida64Fps.h"
#include "MiniFlashText.h"

namespace uspmini {
bool aida64Fresh();
const Aida64FpsHistory* aida64FpsHistory();
bool aida64Snapshot(Aida64Sample& out);

// PC sensors page: two cards (CPU and memory) under the clock, then three
// lines of smaller readings above the alert footer.
constexpr int kAidaTop = 54;
constexpr int kAidaCardW = 108;
constexpr int kAidaCardH = 68;
constexpr int kAidaLinesTop = kAidaTop + kAidaCardH + 5;
constexpr int kAidaStep = 21;
constexpr unsigned kAidaRows = 7;
static_assert(kAidaLinesTop + kAidaStep * 3 <= 190, "overlaps alert footer");

// A reading as a whole number, rounded to nearest (the PC sends hundredths).
inline int aidaWhole(const Aida64Sample& sample, unsigned i) {
  const int32_t raw = sample.values[i];
  return int((raw + (raw < 0 ? -50 : 50)) / 100);
}

// True when reading `i` would be drawn differently as a whole number.
inline bool aidaWholeChanged(const Aida64Sample& old, const Aida64Sample& now, unsigned i) {
  const unsigned bit = 1u << i;
  return ((old.valid ^ now.valid) & bit) ||
         ((now.valid & bit) && aidaWhole(old, i) != aidaWhole(now, i));
}

// 0 for a usual value, 1 from `warn` (drawn yellow), 2 from `high` (red).
inline unsigned aidaLevel(int value, int warn, int high) {
  return value >= high ? 2 : value >= warn ? 1 : 0;
}
// Limits of the levels: load in percent, temperatures in °C.
constexpr int kAidaLoadWarn = 70, kAidaLoadHigh = 90;
constexpr int kAidaCpuWarn = 70, kAidaCpuHigh = 85;
constexpr int kAidaGpuWarn = 75, kAidaGpuHigh = 88;
constexpr int kAidaDriveWarn = 55, kAidaDriveHigh = 70;

inline bool aidaRowChanged(const Aida64Sample& old, const Aida64Sample& now, unsigned i) {
  const unsigned bit = 1u << i;
  return ((old.valid ^ now.valid) & bit) ||
         ((now.valid & bit) && old.values[i] != now.values[i]);
}

// The stream uses hundredths. Keep exact readings without float formatting.
inline void aidaValue(const Aida64Sample& sample, unsigned i, char (&out)[24]) {
  if (i >= kAidaRows || !(sample.valid & (1u << i))) {
    out[0] = '-';
    out[1] = 0;
    return;
  }
  const int32_t raw = sample.values[i];
  unsigned n = raw < 0 ? 0u - unsigned(raw) : unsigned(raw);
  const char* sign = raw < 0 ? "-" : "";
  // Only the first seven readings are drawn as text with a unit.
  const char* unit = i == 0 || i == 3 ? "%" : i == 1 || i == 4 ? " °C" :
                     i == 2 ? " W" : " KB/s";
  // Decimal scaling keeps large network rates inside the LCD value cell.
  if (i >= 5 && n >= 100000) {
    n = (n + 500) / 1000;
    unit = " MB/s";
    if (n >= 100000) {
      n = (n + 500) / 1000;
      unit = " GB/s";
    }
  }
  const unsigned whole = n / 100;
  const unsigned fraction = n - whole * 100;
  if (fraction)
    USP_SNPRINTF(out, sizeof(out), "%s%u.%02u%s", sign, whole, fraction, unit);
  else
    USP_SNPRINTF(out, sizeof(out), "%s%u%s", sign, whole, unit);
}
}
