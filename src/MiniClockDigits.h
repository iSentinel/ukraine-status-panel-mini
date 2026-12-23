#pragma once
#include <time.h>

namespace uspmini {
// Write two digits and a terminator. Display fields are in the range 0..99.
inline void writeClockPair(char* out, unsigned value) {
  out[0] = char('0' + value / 10);
  out[1] = char('0' + value % 10);
  out[2] = '\0';
}

// The two-day power plan can count down to 48:00. Keep 24:00 at midnight.
inline void writePowerTime(char* out, unsigned minutes) {
  writeClockPair(out, minutes / 60);
  out[2] = ':';
  writeClockPair(out + 3, minutes % 60);
}

inline void writeClockHM(char (&hm)[6], const tm& now) {
  writeClockPair(hm, unsigned(now.tm_hour) % 24);
  hm[2] = ':';
  writeClockPair(hm + 3, unsigned(now.tm_min) % 60);
}

inline void writeClockParts(char (&hm)[6], char (&ss)[4], const tm& now) {
  writeClockHM(hm, now);
  ss[0] = ':';
  writeClockPair(ss + 1, unsigned(now.tm_sec) % 60);
}
}  // namespace uspmini
