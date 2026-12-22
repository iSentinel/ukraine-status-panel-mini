#pragma once
#include "MiniAida64Fps.h"
#include "MiniFlashText.h"

namespace uspmini {
bool aida64Fresh();
const Aida64FpsHistory* aida64FpsHistory();
bool aida64Snapshot(Aida64Sample& out);

constexpr int kAidaTop = 54;
constexpr int kAidaStep = 19;
constexpr unsigned kAidaRows = 7;
static_assert(kAidaTop + kAidaStep * kAidaRows <= 190, "overlaps alert footer");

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
