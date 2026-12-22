#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#if defined(ARDUINO_ARCH_ESP8266)
#include <pgmspace.h>
#endif

namespace uspmini {

// Values in hundredths of the displayed unit; validity is per complete event.
struct Aida64Sample {
  int32_t values[8]{};
  uint8_t valid = 0;
};

class Aida64Stream {
 public:
  explicit Aida64Stream(bool requireHttp = false) : requireHttp_(requireHttp) { reset(); }
  bool takeReload() { const bool value = reload_; reload_ = false; return value; }

  void reset() {
    used_ = seen_ = 0;
    overflow_ = reload_ = data_ = cr_ = false;
    clearPending();
    httpOk_ = contentOk_ = false;
  }

  // Keep only one field, not the entire SSE event.
  bool feed(char c, Aida64Sample& out) {
    if (c == '\n') return finish(out);
    if (cr_ || !c) overflow_ = true;
    if (c == '\r') { cr_ = true; return false; }
    if (overflow_) return false;
    if (used_ == sizeof(line_) - 1) { overflow_ = true; return false; }
    line_[used_++] = c;
    if (!data_ && used_ == 6 && !memcmp(line_, "data: ", 6)) {
      if (requireHttp_ && (!httpOk_ || !contentOk_)) { overflow_ = true; return false; }
      data_ = true;
      clearPending();
      seen_ = used_ = 0;
    }
    if (data_ && c == '}' && used_ >= 3 && !memcmp(line_ + used_ - 3, "{|}", 3)) {
      line_[used_ - 3] = 0;
      if (!parseField(line_, pending_, seen_)) overflow_ = true;
      used_ = 0;
    }
    return false;
  }

 private:
  // Invalid slots remain zero; an empty sample needs no further clearing.
  void clearPending() { if (pending_.valid) pending_ = {}; }

  bool finish(Aida64Sample& out) {
    bool ready = false;
    if (overflow_) clearPending();
    else if (data_) {
      line_[used_] = 0;
      if (!seen_ && !strcmp(line_, "ReLoad")) reload_ = true;
      if (used_) clearPending();
    } else if (!used_) {
      if (pending_.valid) { out = pending_; ready = true; }
      clearPending();
    } else {
      line_[used_] = 0;
      if (!strncmp(line_, "HTTP/", 5)) {
        const char* status = strchr(line_, ' ');
        httpOk_ = status && !strncmp(status, " 200", 4) &&
            (status[4] == ' ' || !status[4]);
        contentOk_ = false;
      } else if (!strncmp(line_, "Content-Type: text/event-stream", 31)) {
        contentOk_ = !line_[31] || line_[31] == ';';
      }
      clearPending();
    }
    used_ = seen_ = 0;
    overflow_ = data_ = cr_ = false;
    return ready;
  }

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

  static bool parseField(char* p, Aida64Sample& out, uint8_t& seen) {
    // Offsets delimit the exact label prefixes, including the trailing space.
    static constexpr char keys[]
#if defined(ARDUINO_ARCH_ESP8266)
        PROGMEM
#endif
        =
        "CPU_LOAD CPU_TEMP CPU_POWER RAM_LOAD SSD_TEMP NET_RX NET_TX FPS ";
    constexpr uint8_t kKeyBytes = 64;
    static constexpr uint8_t offsets[]
#if defined(ARDUINO_ARCH_ESP8266)
        PROGMEM
#endif
        = {0, 9, 18, 28, 37, 46, 53, 60, kKeyBytes};
    static_assert(sizeof(offsets) == 9 && sizeof(keys) == kKeyBytes + 1,
                  "sensor label table dimensions");

      char* value = strchr(p, '|');
      if (value) {
        ++value;
        // Both sources share the same optional FPS slot.
        if ((value[0] == 'A' && !strncmp(value, "AIDA FPS ", 9)) ||
            (value[0] == 'R' && !strncmp(value, "RTSS FPS ", 9)))
          value += 5;
        uint8_t first, end;
        switch (*value) {
          case 'C': first = 0; end = 3; break;
          case 'R': first = 3; end = 4; break;
          case 'S': first = 4; end = 5; break;
          case 'N': first = 5; end = 7; break;
          case 'F': first = 7; end = 8; break;
          default: return true;
        }
        for (uint8_t i = first; i < end; ++i) {
          uint8_t bounds[2];
#if defined(ARDUINO_ARCH_ESP8266)
          memcpy_P(bounds, offsets + i, sizeof(bounds));
#else
          memcpy(bounds, offsets + i, sizeof(bounds));
#endif
          const size_t len = bounds[1] - bounds[0];
          char key[10];
#if defined(ARDUINO_ARCH_ESP8266)
          memcpy_P(key, keys + bounds[0], len);
#else
          memcpy(key, keys + bounds[0], len);
#endif
          if (strncmp(value, key, len)) continue;
          const uint8_t bit = uint8_t(1u << i);
          if (seen & bit) return false;
          seen |= bit;
          int32_t n;
          const char* unit = i == 0 || i == 3 ? "%" :
              i == 1 || i == 4 ? "\xc2\xb0" "C" :
              i == 2 ? " W" : i == 7 ? " FPS" : " KB/s";
          if (number(value + len, unit, n) &&
              ((i != 0 && i != 3) || (n >= 0 && n <= 10000)) &&
              ((i == 1 || i == 4) || n >= 0) && (i != 7 || n <= 1000000)) {
            out.values[i] = n;
            out.valid |= bit;
          }
          break;  // Sensor keys are mutually exclusive.
        }
      }
    return true;
  }

  // Only written bytes are inspected; finish() terminates the string.
  char line_[96];
  Aida64Sample pending_{};
  uint8_t used_ = 0, seen_ = 0;
  bool overflow_ : 1;
  bool reload_ : 1;
  bool data_ : 1;
  bool cr_ : 1;
  bool requireHttp_ : 1;
  bool httpOk_ : 1;
  bool contentOk_ : 1;
};

}  // namespace uspmini
