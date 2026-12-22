#pragma once
#include "MiniAida64Fps.h"
#include "MiniFlashText.h"

namespace uspmini {
bool aida64Fresh();
const Aida64FpsHistory* aida64FpsHistory();
// A complete accepted frame always has at least one valid field. Return an
// owned snapshot, empty only when stale: no preliminary buffer clearing.
Aida64Sample aida64Snapshot();

constexpr int kAidaTop = 54;
constexpr int kAidaStep = 19;
constexpr unsigned kAidaRows = 7;
static_assert(kAidaTop + kAidaStep * kAidaRows <= 190, "overlaps alert footer");

// The graph has at most 60 points and this is their maximum (at least 60).
// Compute one reciprocal per redraw, not one division per point.
// For value <= peak <= UINT16_MAX, numerator * reciprocal <= 36 * 2^24.
// The provisional quotient is short by less than one, corrected exactly.
class Aida64GraphScale {
 public:
  explicit Aida64GraphScale(uint16_t peak)
      : peak_(peak < 60 ? 60 : peak), reciprocal_((1u << 24) / peak_) {}
  unsigned height(uint16_t value) const {
    const uint32_t numerator = uint32_t(value) * 36u;
    const uint32_t q = (numerator * reciprocal_) >> 24;
    return q + ((q + 1) * peak_ <= numerator);
  }
 private:
  uint32_t peak_;
  uint32_t reciprocal_;
};

inline bool aidaRowChanged(const Aida64Sample& old, const Aida64Sample& now, unsigned i) {
  const unsigned bit = 1u << i;
  return ((old.valid ^ now.valid) & bit) ||
         ((now.valid & bit) && old.values[i] != now.values[i]);
}

// Write unsigned decimal digits directly into the caller's buffer.
// The value needs at most ten characters; return the end for a suffix.
inline char* aidaUnsigned(char* out, uint32_t value) {
  char* end = out;
  do {
    const uint32_t quotient = value / 10;
    *end++ = char('0' + (value - quotient * 10));
    value = quotient;
  } while (value);
  for (char* last = end - 1; out < last; ++out, --last) {
    const char ch = *out;
    *out = *last;
    *last = ch;
  }
  return end;
}

// The stream uses hundredths. Preserve exact readings and units without
// going through the general-purpose printf formatter.
inline void aidaValue(const Aida64Sample& sample, unsigned i, char (&out)[24]) {
  if (i >= kAidaRows || !(sample.valid & (1u << i))) {
    out[0] = '-';
    out[1] = 0;
    return;
  }
  const int32_t raw = sample.values[i];
  unsigned n = raw < 0 ? 0u - unsigned(raw) : unsigned(raw);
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
  // Even INT32_MIN needs fewer than 24 bytes including sign and unit.
  char* end = out;
  if (raw < 0) *end++ = '-';
  end = aidaUnsigned(end, whole);
  if (fraction) {
    *end++ = '.';
    const unsigned tens = fraction / 10;
    *end++ = char('0' + tens);
    *end++ = char('0' + fraction - tens * 10);
  }
  strcpy(end, unit);
}
}
