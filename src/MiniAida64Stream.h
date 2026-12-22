#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace uspmini {

// Values in hundredths of the displayed unit; validity is per complete event.
struct Aida64Sample {
  int32_t values[8]{};
  uint8_t valid = 0;
};

class Aida64Stream {
 public:
  bool takeReload() { const bool value = reload_; reload_ = false; return value; }

  void reset() { used_ = 0; overflow_ = false; reload_ = false; pending_ = {}; }

  // Feed raw response bytes, including repeated HTTP headers. Publish only
  // complete data lines terminated by the SSE blank line.
  bool feed(char c, Aida64Sample& out) {
    // Only accept CR immediately before LF. Never splice fields across
    // a control byte or let a NUL hide a malformed suffix.
    if (c != '\n' && (!c || (used_ && line_[used_ - 1] == '\r')))
      overflow_ = true;
    if (c != '\n') {
      if (used_ < sizeof(line_) - 1) line_[used_++] = c;
      else overflow_ = true;
      return false;
    }
    if (used_ && line_[used_ - 1] == '\r') --used_;
    bool ready = false;
    if (!overflow_) {
      line_[used_] = 0;
      if (!used_) {
        if (pending_.valid) { out = pending_; ready = true; }
        pending_ = {};
      } else if (!strncmp(line_, "data: ", 6)) {
        pending_ = {};
        if (!strcmp(line_ + 6, "ReLoad")) reload_ = true;
        else parse(line_ + 6, pending_);
      } else {
        pending_ = {};
      }
    } else {
      pending_ = {};
    }
    used_ = 0;
    overflow_ = false;
    return ready;
  }

 private:
  static bool number(const char* p, const char* unit, int32_t& out) {
    bool negative = *p == '-';
    if (negative) ++p;
    if (*p < '0' || *p > '9') return false;
    int32_t n = 0;
    while (*p >= '0' && *p <= '9') {
      if (n > 1000000) return false;
      n = n * 10 + (*p++ - '0');
    }
    n *= 100;
    if (*p == '.') {
      ++p;
      if (*p < '0' || *p > '9') return false;
      n += 10 * (*p++ - '0');
      if (*p >= '0' && *p <= '9') n += *p++ - '0';
      if (*p >= '0' && *p <= '9') return false;
    }
    if (strcmp(p, unit)) return false;
    out = negative ? -n : n;
    return true;
  }

  static void parse(char* p, Aida64Sample& out) {
    static const char* const keys[] = {
        "CPU_LOAD ", "CPU_TEMP ", "CPU_POWER ", "RAM_LOAD ",
        "SSD_TEMP ", "NET_RX ", "NET_TX ", "FPS "};
    static const char* const units[] = {
        "%", "\xc2\xb0" "C", " W", "%", "\xc2\xb0" "C", " KB/s", " KB/s", " FPS"};
    uint8_t seen = 0;
    while (char* end = strstr(p, "{|}")) {
      *end = 0;
      char* value = strchr(p, '|');
      if (value) {
        ++value;
        // Both sources share the same optional FPS slot.
        if (!strncmp(value, "AIDA FPS ", 9) || !strncmp(value, "RTSS FPS ", 9))
          value += 5;
        for (uint8_t i = 0; i < 8; ++i) {
          const size_t len = strlen(keys[i]);
          if (strncmp(value, keys[i], len)) continue;
          const uint8_t bit = uint8_t(1u << i);
          if (seen & bit) { out = {}; return; }
          seen |= bit;
          int32_t n;
          if (number(value + len, units[i], n) &&
              ((i != 0 && i != 3) || (n >= 0 && n <= 10000)) &&
              ((i == 1 || i == 4) || n >= 0) && (i != 7 || n <= 1000000)) {
            out.values[i] = n;
            out.valid |= bit;
          }
        }
      }
      p = end + 3;
    }
    if (*p) out = {};
  }

  char line_[256]{};
  size_t used_ = 0;
  bool overflow_ = false, reload_ = false;
  Aida64Sample pending_{};
};

}  // namespace uspmini
