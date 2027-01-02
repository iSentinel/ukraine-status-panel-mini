#pragma once

// The USP Hub at home: an optional server that loads weather, exchange rates
// and the outage schedule once for all panels
// (https://github.com/iSentinel/ukraine-status-panel-hub). The panel asks it
// first and the source itself when the Hub has no answer. Alerts and new
// firmware never come from it. docs/HUB.md, tests/test_hub.cpp.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "MiniShelly.h"   // validShellyHost(): a plain IPv4 address

namespace uspmini {

constexpr size_t kHubSize = sizeof("255.255.255.255:65535");
constexpr size_t kHttpsSize = sizeof("https://") - 1;
// The Hub answers within a second, or says that it cannot.
constexpr uint16_t kHubConnectMs = 500;
constexpr uint16_t kHubAnswerMs = 1500;
constexpr uint32_t kHubPauseMs = 5UL * 60 * 1000;   // after a failure
// How old an answer may be, counted from the source ("Age" of the Hub). The
// other data has the same limit as without the Hub.
constexpr uint32_t kHubPowerAgeSec = 120;
constexpr uint32_t kHubWeatherAgeSec = 600;
constexpr int kHubNoAnswer = 503;   // no fresh answer now; the Hub works

/** True for "192.168.1.10:8080", and for "": no Hub. */
inline bool validHub(const char* text, size_t size) {
  if (!size) return true;
  const char* const colon = static_cast<const char*>(memchr(text, ':', size));
  char host[sizeof("255.255.255.255")];
  if (!colon || size >= kHubSize || size_t(colon - text) >= sizeof(host)) return false;
  memcpy(host, text, size_t(colon - text));
  host[colon - text] = 0;
  uint32_t port = 0;
  const char* const end = text + size;
  if (end - colon > 6) return false;   // more than five digits
  for (const char* p = colon + 1; p < end; ++p) {
    if (*p < '0' || *p > '9') return false;
    port = port * 10 + uint32_t(*p - '0');
  }
  return validShellyHost(host) && port && port <= 65535;
}

/** Whether the Hub is asked now, and how it has answered so far. */
class HubState {
 public:
  /** Sets the address ("" for none). A new one is asked at once. */
  void use(const char* address) {
    if (!strcmp(address, address_)) return;
    strncpy(address_, address, kHubSize - 1);   // validHub() has checked it
    paused_ = false;
  }
  const char* address() const { return address_; }
  bool used() const { return address_[0] != 0; }
  bool paused() const { return paused_; }
  uint32_t answers() const { return answers_; }

  bool ready(uint32_t now) {
    if (paused_ && now - failedAt_ >= kHubPauseMs) paused_ = false;
    return used() && !paused_;
  }
  /** Notes how a request ended; `status` is the HTTP code. */
  void note(bool ok, int status, uint32_t now) {
    if (ok) {
      ++answers_;
    } else if (status != kHubNoAnswer) {
      paused_ = true;
      failedAt_ = now;
    }
  }

 private:
  char address_[kHubSize] = {};
  uint32_t failedAt_ = 0, answers_ = 0;
  bool paused_ = false;
};

/** The one Hub of this panel. */
inline HubState& hubState() {
  static HubState state;
  return state;
}

}  // namespace uspmini
