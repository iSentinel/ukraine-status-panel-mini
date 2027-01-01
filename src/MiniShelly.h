#pragma once
// Mains voltage from a Shelly meter in the home network.
//
// The panel asks the Shelly directly over plain HTTP (local network only, no
// internet, no encryption), for example
//   http://192.168.1.50/rpc/EM.GetStatus?id=0
// and reads the voltage of one phase from the short JSON answer. Only an
// IPv4 address is accepted: looking up a name could hold the panel for
// seconds when the name server does not answer.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash

// Build switch: 1 (default) includes the Shelly voltage screen, 0 builds a
// firmware without it (no requests, no screen, no status fields), for panels
// that have no Shelly. The settings stay in the config file either way, so
// a settings export from one build imports into the other.
#ifndef USP_MINI_SHELLY
#define USP_MINI_SHELLY 1
#endif

namespace uspmini {
/** Shelly models, by the request that gives their voltage. */
enum class ShellyType : uint8_t {
  ThreePhase = 0,   // Pro 3EM: EM.GetStatus, fields a_/b_/c_voltage
  Em1 = 1,          // Pro EM-50, EM Gen3: EM1.GetStatus, field voltage
  Pm1 = 2,          // PM Mini: PM1.GetStatus, field voltage
  Switch = 3,       // 1PM, Plus 1PM: Switch.GetStatus, field voltage
};
constexpr uint8_t kShellyTypeCount = 4;
// Longest supported IPv4 RPC URL, including the terminator.
constexpr size_t kShellyUrlCapacity = sizeof("http://255.255.255.255/rpc/Switch.GetStatus?id=0");

/** True for a dotted IPv4 address such as "192.168.1.50". */
inline bool validShellyHost(const char* host) {
  if (!host) return false;
  int parts = 0;
  const char* p = host;
  while (parts < 4) {
    if (*p < '0' || *p > '9') return false;
    int value = 0, digits = 0;
    while (*p >= '0' && *p <= '9') {
      value = value * 10 + (*p++ - '0');
      if (++digits > 3 || value > 255) return false;
    }
    ++parts;
    if (parts < 4 && *p++ != '.') return false;
  }
  return *p == 0;
}

/** The request address for `type` on `host`. Returns false if it does not fit. */
inline bool shellyUrl(const char* host, ShellyType type, char* out, size_t size) {
  static const char* const kMethods[kShellyTypeCount] = {
      "EM.GetStatus", "EM1.GetStatus", "PM1.GetStatus", "Switch.GetStatus"};
  const unsigned t = unsigned(type) < kShellyTypeCount ? unsigned(type) : 0;
  const int n = USP_SNPRINTF(out, size, "http://%s/rpc/%s?id=0", host, kMethods[t]);
  return n > 0 && size_t(n) < size;
}

/** A reading is believed only inside this range (volts). */
inline bool plausibleVoltage(float v) { return v >= 0.0f && v <= 400.0f; }

/** How the voltage compares with the norm 230 V ±10 % (207..253 V). */
enum class VoltageLevel : uint8_t { None, VeryLow, Low, Normal, High, VeryHigh };
inline VoltageLevel voltageLevel(float v) {
  if (v < 50) return VoltageLevel::None;        // no mains at all
  if (v < 196) return VoltageLevel::VeryLow;
  if (v < 207) return VoltageLevel::Low;
  if (v <= 253) return VoltageLevel::Normal;
  if (v <= 264) return VoltageLevel::High;
  return VoltageLevel::VeryHigh;
}

/** How the panel shows the Shelly: not set, not read yet, current, or the
 *  last good reading is old (the shown value may be out of date). */
enum class ShellyView : uint8_t { Off, Unknown, Reported, Stale };

/** What the panel knows from the Shelly. */
struct ShellyStatus {
  float volts[3] = {0, 0, 0};   // all phases of a Pro 3EM, else only [0]
  uint8_t count = 0;            // phases read (0 until the first reading)
  uint32_t goodAt = 0;          // millis() of the last good reading
};

/**
 * Finds the voltages in the answer of a Shelly, which comes byte by byte.
 *
 * The answer is one JSON object, for example
 * {"id":0,"voltage":230.4,"aenergy":{"total":12.5}}. The Pro 3EM names its
 * phases a_voltage, b_voltage and c_voltage. Only the fields directly in
 * that object count; nothing else of the answer is kept.
 */
class ShellyScan {
 public:
  explicit ShellyScan(ShellyType type) : type_(type) { begin(); }

  /** Take the next byte. False when this cannot be the answer of a Shelly. */
  bool feed(char c) {
    if (inText_) return feedText(c);
    if (c == ' ' || c == '\r' || c == '\n' || c == '\t') return feedSpace();
    if (!depth_ && c != '{') return false;
    if (c == '"') {
      inText_ = true;
      phase_ = kNoPhase;   // a value in quotes is not a number
      begin();
    } else if (c == '{' || c == '[') {
      phase_ = kNoPhase;
      squares_ = uint16_t(squares_ << 1 | (c == '['));
      return ++depth_ < kDeepest;
    } else if (c == ':') {
      phase_ = depth_ == 1 ? phaseOfWord() : kNoPhase;
      begin();
    } else if (c == ',' || c == '}' || c == ']') {
      if (phase_ != kNoPhase) takeNumber();
      phase_ = kNoPhase;
      if (c != ',') return close(c == ']');
    } else {
      keep(c);
    }
    return true;
  }

  /** True after the last bracket of the answer. */
  bool closed() const { return closed_; }

  /** Copies the voltages; false when one is missing or cannot be right. */
  bool result(ShellyStatus& out) const {
    const uint8_t phases = type_ == ShellyType::ThreePhase ? 3 : 1;
    if (found_ != (1u << phases) - 1) return false;
    for (uint8_t i = 0; i < phases; ++i) out.volts[i] = volts_[i];
    out.count = phases;
    return true;
  }

 private:
  static constexpr uint8_t kNoPhase = 255;
  static constexpr uint8_t kDeepest = 10;   // brackets inside each other

  bool feedText(char c) {
    if (escaped_) escaped_ = false;
    else if (c == '\\') escaped_ = true;
    else if (c == '"') inText_ = false;
    else keep(c);
    return true;
  }

  // A space ends a number, so one is kept to find "2 30".
  bool feedSpace() {
    if (phase_ != kNoPhase && size_ && word_[size_ - 1] != ' ') keep(' ');
    return true;
  }

  // False for a bracket of the other kind than the one that was opened.
  bool close(bool square) {
    if (bool(squares_ & 1) != square) return false;
    squares_ >>= 1;
    closed_ = !--depth_;
    return true;
  }

  void begin() { word_[size_ = 0] = 0; }

  // Keeps a name or a number. One that does not fit becomes an empty text,
  // which is neither a known name nor a number.
  void keep(char c) {
    if (size_ < sizeof(word_) - 1) {
      word_[size_++] = c;
      word_[size_] = 0;
    } else {
      word_[0] = 0;
    }
  }

  // The phase whose voltage has the name just read, kNoPhase for others.
  uint8_t phaseOfWord() const {
    if (type_ != ShellyType::ThreePhase) return USP_TEXT_IS(word_, "voltage") ? 0 : kNoPhase;
    const bool known = word_[0] >= 'a' && word_[0] <= 'c' && USP_TEXT_IS(word_ + 1, "_voltage");
    return known ? uint8_t(word_[0] - 'a') : kNoPhase;
  }

  // Reads "230.4". Anything else, such as null or 23e1, is not a voltage.
  void takeNumber() {
    float value = 0, step = 0;
    if (size_ && word_[size_ - 1] == ' ') --size_;
    if (!size_ || (word_[0] == '0' && size_ > 1 && word_[1] != '.')) return;
    for (uint8_t i = 0; i < size_; ++i) {
      if (word_[i] == '.' && i && step == 0) { step = 1; continue; }
      if (word_[i] < '0' || word_[i] > '9') return;
      const float digit = float(word_[i] - '0');
      if (step == 0) value = value * 10 + digit;
      else value += digit * (step /= 10);
    }
    if (step == 1 || !plausibleVoltage(value)) return;   // 1: nothing after the point
    volts_[phase_] = value;
    found_ |= 1u << phase_;
  }

  const ShellyType type_;
  char word_[24];
  uint16_t squares_ = 0;   // the open brackets, one bit each: 1 is "["
  uint8_t size_ = 0, depth_ = 0, phase_ = kNoPhase, found_ = 0;
  bool inText_ = false, escaped_ = false, closed_ = false;
  float volts_[3] = {0, 0, 0};
};
}  // namespace uspmini
