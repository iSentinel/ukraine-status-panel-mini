#pragma once
#include <stdint.h>
#include <string.h>

#include "MiniFlashText.h"

// Copies a quoted word into `dst`; on the panel the word stays in flash.
#ifdef ARDUINO
#define WIFILOG_COPY(dst, word) strcpy_P(dst, PSTR(word))
#else
#define WIFILOG_COPY(dst, word) strcpy(dst, word)
#endif

// Wi-Fi event journal (issue 42): the last kSlots Wi-Fi events, kept in
// memory that survives a restart (RTC memory on the ESP8266), so that after
// a lost connection the panel can still tell, once it is back on the network,
// what happened: which join attempts failed and why, when setup mode started,
// on which radio channel, and why the panel restarted.
//
// Nothing here needs Arduino or SDK headers, so tests/test_wifi_log.cpp
// builds it on a computer. The storage is a template parameter: any type
// with `uint32_t read(unsigned i)` and `void write(unsigned i, uint32_t v)`
// for word indexes 0..kWords-1 (Net.cpp passes the RTC words).
//
// Word map: word 0 = magic, word 1 = state (next slot, boot number, number
// of used slots), words 2..32 = the events, one 32-bit word each:
//   bits 31..16 seconds since boot (stops at 65535, about 18 hours)
//   bits 15..11 event type (Event below)
//   bits 10..8  boot number, 0..7, counting round
//   bits  7..0  value (its meaning depends on the type)
// No network names, addresses or passwords are kept.
namespace wifilog {

static const unsigned kSlots = 31;
static const unsigned kWords = kSlots + 2;
// Layout 2: the journal starts at RTC word 43 (layout 1 started at 42).
// The magic has 31 in the event type bits (15..11), a type no event uses,
// so after an update from layout 1 the old event that now sits in word 0
// can never pass for the magic: the journal simply starts empty.
static const uint32_t kMagic = 0x574CF832;

enum Event : uint8_t {
  kBoot      = 1,   // panel started; value = reset reason code of the chip
  kRestart   = 2,   // panel restarts itself on purpose; value = RestartCause
  kSeen      = 3,   // scan result for a saved network; value = channel, 0 = not seen
  kRssi      = 4,   // signal of that network; value = minus the RSSI in dBm
  kJoin      = 5,   // join attempt starts; value = network index, +128 in setup mode
  kAssoc     = 6,   // joined the router, no IP address yet; value = channel
  kDisc      = 7,   // disconnect; value = reason code (only when it changes)
  kFail      = 8,   // attempt ran out of time; value = disconnects in it (max 255)
  kGotIp     = 9,   // got an IP address; value = channel
  kApStart   = 10,  // setup hotspot started; value = its channel
  kChannel   = 11,  // radio channel at the start of a setup-mode retry
  kApClient  = 12,  // device on the setup hotspot; value 1 = joined, 0 = left
  kFound     = 13,  // networks the scan heard in all; 255 = the scan failed
  kKeep      = 14,  // setup-mode join kept without restart; value = free KB
};

enum RestartCause : uint8_t {
  kByWebPage = 1,   // asked in the web page: settings, firmware update, restart
  kByRetry   = 2,   // setup-mode retry joined, too little memory to keep it
  kByRescue  = 3,   // rescue mode, or the quiet time after a crash, ended
  kByDeadLink = 4,  // a dead connection did not come back (KeepAliveGuard.h)
  // The values are kept in the journal across restarts, so they never change.
  kByLinkLost = 5,  // setup-mode retry joined, link gone after the hotspot was off
};

// One event as a 32-bit word (see the word map above).
inline uint32_t pack(uint32_t seconds, uint8_t type, uint8_t boot, uint8_t value) {
  const uint32_t sec = seconds > 0xFFFF ? 0xFFFF : seconds;
  return (sec << 16) | (uint32_t(type & 0x1F) << 11) | (uint32_t(boot & 7) << 8) | value;
}
inline uint16_t seconds(uint32_t w) { return uint16_t(w >> 16); }
inline uint8_t  type(uint32_t w)    { return uint8_t((w >> 11) & 0x1F); }
inline uint8_t  boot(uint32_t w)    { return uint8_t((w >> 8) & 7); }
inline uint8_t  value(uint32_t w)   { return uint8_t(w); }

// The state word: next slot (bits 7..0), boot number (15..8), used slots (23..16).
inline uint32_t state(uint8_t next, uint8_t bootNo, uint8_t used) {
  return uint32_t(next) | (uint32_t(bootNo) << 8) | (uint32_t(used) << 16);
}
inline uint8_t stateNext(uint32_t s) { return uint8_t(s); }
inline uint8_t stateBoot(uint32_t s) { return uint8_t(s >> 8); }
inline uint8_t stateUsed(uint32_t s) { return uint8_t(s >> 16); }

// True when the stored words are a journal this firmware wrote. After a
// power cut the RTC memory holds random bits: then the magic or the slot
// numbers do not fit.
template <class Store> bool valid(Store& st) {
  const uint32_t s = st.read(1);
  return st.read(0) == kMagic && stateNext(s) < kSlots && stateUsed(s) <= kSlots &&
         stateBoot(s) < 8;
}

// Call once at boot: keeps a valid journal (or starts an empty one) and
// counts this boot. Returns the boot number events of this run get.
template <class Store> uint8_t begin(Store& st) {
  if (!valid(st)) {
    st.write(0, kMagic);
    st.write(1, state(0, 7, 0));   // the first boot becomes number 0
  }
  const uint32_t s = st.read(1);
  const uint8_t bootNo = uint8_t((stateBoot(s) + 1) & 7);
  st.write(1, state(stateNext(s), bootNo, stateUsed(s)));
  return bootNo;
}

// Add one event; the oldest one is overwritten once all slots are used.
// Two writes: the event, then the state word. A reset between them leaves a
// valid journal without that event (or, with a full ring, with the oldest
// event replaced by the new one in its place). The caller must not run two
// add() calls at the same time: there is no lock.
template <class Store> void add(Store& st, uint32_t sec, uint8_t type, uint8_t val) {
  if (!valid(st)) return;   // begin() was not called: write nothing
  const uint32_t s = st.read(1);
  const uint8_t next = stateNext(s);
  const uint8_t used = stateUsed(s) < kSlots ? stateUsed(s) + 1 : kSlots;
  st.write(2 + next, pack(sec, type, stateBoot(s), val));
  st.write(1, state(uint8_t((next + 1) % kSlots), stateBoot(s), used));
}

// Number of stored events.
template <class Store> unsigned count(Store& st) {
  return valid(st) ? stateUsed(st.read(1)) : 0;
}

// Event `i`, counted from the oldest (0) to the newest (count() - 1).
template <class Store> uint32_t at(Store& st, unsigned i) {
  const uint32_t s = st.read(1);
  const unsigned first = (stateNext(s) + kSlots - stateUsed(s)) % kSlots;
  return st.read(2 + (first + i) % kSlots);
}

// Short English name of event type `t` into `name` (at least 9 bytes),
// "?" for an unknown type. The names stay in flash on the panel.
inline void typeName(uint8_t t, char* name) {
  switch (t) {
    case kBoot:     WIFILOG_COPY(name, "boot"); break;
    case kRestart:  WIFILOG_COPY(name, "restart"); break;
    case kSeen:     WIFILOG_COPY(name, "seen"); break;
    case kRssi:     WIFILOG_COPY(name, "rssi"); break;
    case kJoin:     WIFILOG_COPY(name, "join"); break;
    case kAssoc:    WIFILOG_COPY(name, "assoc"); break;
    case kDisc:     WIFILOG_COPY(name, "disc"); break;
    case kFail:     WIFILOG_COPY(name, "fail"); break;
    case kGotIp:    WIFILOG_COPY(name, "ip"); break;
    case kApStart:  WIFILOG_COPY(name, "ap"); break;
    case kChannel:  WIFILOG_COPY(name, "chan"); break;
    case kApClient: WIFILOG_COPY(name, "apclient"); break;
    case kFound:    WIFILOG_COPY(name, "found"); break;
    case kKeep:     WIFILOG_COPY(name, "keep"); break;
    default:        WIFILOG_COPY(name, "?"); break;
  }
}

// One event as text for /api/status, for example "b3 +12s disc 4"
// (boot 3, 12 s after start, disconnect with reason code 4).
// `buf` should hold at least kTextSize bytes.
static const unsigned kTextSize = 28;
inline void text(uint32_t w, char* buf, unsigned size) {
  char name[9];
  typeName(type(w), name);
  USP_SNPRINTF(buf, size, "b%u +%us %s %u", unsigned(boot(w)), unsigned(seconds(w)), name,
               unsigned(value(w)));
}

// Keeps the journal short during one join attempt. The chip retries on its
// own and may report the same disconnect ten times in 30 s, which would push
// the start of the story out of the 31 slots. Within one attempt only a
// change of the reason (or of the channel) is written, and the number of
// disconnects goes into the kFail event at the end.
struct AttemptFilter {
  uint8_t lastReason = 0;
  uint8_t lastChannel = 0;
  uint8_t disconnects = 0;

  void reset() { lastReason = lastChannel = disconnects = 0; }
  // True when this disconnect reason should be written.
  bool disconnect(uint8_t reason) {
    if (disconnects < 255) disconnects++;
    if (reason == lastReason) return false;
    lastReason = reason;
    return true;
  }
  // True when this association should be written.
  bool associated(uint8_t channel) {
    if (channel == lastChannel) return false;
    lastChannel = channel;
    return true;
  }
};

}  // namespace wifilog
