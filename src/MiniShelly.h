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

/** The JSON field with the voltage: "a_voltage".."c_voltage" for the Pro 3EM
 *  (phase 0..2), "voltage" for the others. */
inline const char* shellyField(ShellyType type, uint8_t phase) {
  static const char* const kPhases[3] = {"a_voltage", "b_voltage", "c_voltage"};
  return type == ShellyType::ThreePhase ? kPhases[phase < 3 ? phase : 0] : "voltage";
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
}  // namespace uspmini
