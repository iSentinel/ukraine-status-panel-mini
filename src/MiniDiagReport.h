#pragma once
// The report of the diagnostic firmware and the rules for sending it
// (docs/DIAG_FIRMWARE.md). Only the build with -D USP_MINI_DIAG_REPORTS=1
// uses this file; every other build sends nothing.
//
// A report holds numbers and words from fixed lists. DiagData below is
// everything that can get into it, and it has no field for a password, a
// key, an address or the name of a network. The server that takes the
// reports refuses any other field (collector/ in ukraine-status-panel-hub).
//
// A report never changes once it is made: it is kept in flash and sent again
// until the server has it. So nothing is counted twice.
// Only plain C++ here, so the host test can check it
// (tests/test_diag_report.cpp).
#include <stdarg.h>
#include <stdint.h>
#include "CrashRecord.h"
#include "MiniFailSteps.h"
#include "MiniFlashText.h"
#include "MiniSourceFails.h"
#include "RestartWhy.h"

namespace uspmini {

constexpr size_t kDiagReportMax = 1536;         // the server takes no more bytes
constexpr uint32_t kDiagFirstMs = 180000;       // nothing in the first 3 minutes
constexpr uint32_t kDiagEveryMs = 900000;       // a report every 15 minutes
constexpr uint32_t kDiagGapMs = 65000;          // the server takes one a minute
constexpr uint32_t kDiagLongestPauseMs = 3600000;
constexpr uint32_t kDiagUnsentMs = 300000;      // next try of a request that was not sent
constexpr uint32_t kDiagHourMs = 3600000;
constexpr uint32_t kDiagKeepSec = 20 * 86400;   // a report not sent for longer is dropped
constexpr uint8_t kDiagHours = 48;              // hours without the server that are kept

/** What the panel keeps in flash about its reports. */
struct DiagState {
  uint32_t magic;
  uint8_t id[16];       // random number of the panel, says nothing about it
  uint8_t key[16];      // random too: proves that a report is from this panel
  uint32_t boot;        // number of this start, higher at every start
  uint32_t madeAt;      // Unix time of the report that waits
  uint16_t starts;      // starts since the last report was made
  uint16_t crashes;     // how many of them came after a crash
  uint32_t waiting;     // what the server still has to be told, see below
};
// Values of DiagState::waiting: nothing, a report, or the wish of the owner to
// delete the data on the server, which replaces the report that waited. A new
// report stays "untried" until a request with it has ended in any way. When
// the panel starts with an untried one or with a deletion, it may have
// crashed while sending, so it then waits an hour (DiagTimer).
constexpr uint32_t kDiagNone = 0, kDiagTried = 1, kDiagUntried = 2, kDiagForget = 3;
static_assert(sizeof(DiagState) == 52, "the file in flash has no gaps");
constexpr uint32_t kDiagMagic = 0x31475044;   // "DPG1"

/** True when a report made at `madeAt` is too old to be sent: the server
 *  knows a repeat for 30 days only and would then count it twice. Also true
 *  for one from a day or more in the future: its age is not known. */
constexpr bool diagExpired(uint32_t madeAt, uint32_t epoch) {
  return int32_t(epoch - madeAt) > int32_t(kDiagKeepSec) || int32_t(epoch - madeAt) < -86400;
}

/** One hour in which the server got nothing. */
struct DiagHour {
  uint32_t at;          // Unix time of its end
  uint16_t low;         // lowest free memory since the start, bytes
  uint8_t drops;        // losses of the Wi-Fi in this hour
  uint8_t starts;       // 1: the panel started in it
};
static_assert(sizeof(DiagHour) == 8, "the file in flash has no gaps");

/** Counters that only grow while the panel runs. */
struct DiagCounters {
  uint32_t drops = 0, reordered = 0, lost = 0, skips = 0;
  uint32_t checks = 0, good = 0, memory = 0;   // alert checks
  uint16_t fails[kSourceCount] = {};
  uint16_t steps[kFailStepCount] = {};
  uint16_t unsent = 0;   // requests that the panel did not send, all sources together
};

// Features that are switched on, as bits of DiagData::on.
constexpr uint8_t kDiagFeatureCount = 16;
enum DiagFeature : uint8_t {
  DiagAlerts, DiagMap, DiagWeather, DiagWeather2, DiagAir, DiagPower, DiagShelly, DiagCurrency,
  DiagCrypto, DiagFuel, DiagSports, DiagSvitlobot, DiagMqtt, DiagRelay, DiagAida64, DiagHistory
};
constexpr char kDiagFeatures[kDiagFeatureCount][10] USP_FLASH = {
    "alerts", "map", "weather", "weather2", "air", "power", "shelly", "currency",
    "crypto", "fuel", "sports", "svitlobot", "mqtt", "relay", "aida64", "history"};

/** Everything that can get into a report. */
struct DiagData {
  DiagState state = {};
  uint32_t n = 1;             // number of the report since the start
  uint32_t sec = 0;           // seconds that `now` minus `before` covers
  uint32_t up = 0;            // seconds since the start
  RestartWhy start = RestartWhy::Restart;
  uint32_t free = 0, low = 0, block = 0, stack = 0;   // memory, bytes
  int rssi = 0;
  uint8_t channel = 0, reason = 0;
  uint32_t longestSec = 0;    // the longest loss of the Wi-Fi since the start
  uint32_t lateMs = 0;        // the latest alert check since the start
  uint16_t on = 0;
  DiagCounters now, before;
  bool crashed = false;       // `crash` is new since the last report
  CrashSnapshot crash = {};
  uint32_t epoch = 0;
  DiagHour hours[kDiagHours] = {};
  uint8_t hourCount = 0;
  unsigned lines = 0;         // lines of the Wi-Fi journal
  void (*line)(unsigned i, char* out, unsigned size) = nullptr;
};

/** Puts text into a buffer of a fixed size. A piece that does not fit is
 *  left out as a whole, and so is everything that take() then gives up. */
class DiagText {
 public:
  DiagText(char* out, size_t size) : out_(out), size_(size) { out_[0] = 0; }

  /** Text with values, as in snprintf(); the format is in flash (PSTR()). */
  void add(const char* format, ...) {
    if (!fits_) return;
    va_list values;
    va_start(values, format);
#ifdef ARDUINO
    const int n = vsnprintf_P(out_ + used_, size_ - used_, format, values);
#else
    const int n = vsnprintf(out_ + used_, size_ - used_, format, values);
#endif
    va_end(values);
    fits_ = n >= 0 && size_t(n) < size_ - used_;
    if (fits_) used_ += size_t(n);
    else out_[used_] = 0;
  }
  bool fits() const { return fits_; }
  size_t used() const { return used_; }
  size_t room() const { return size_ - 1 - used_; }
  /** Go back to an earlier end of the text. */
  void cut(size_t used) {
    used_ = used;
    out_[used_] = 0;
    fits_ = true;
  }

 private:
  char* out_;
  size_t size_, used_ = 0;
  bool fits_ = true;
};

/** 16 bytes as 32 hexadecimal digits and an end mark. */
inline void diagHex(const uint8_t* bytes, char* out) {
  for (uint8_t i = 0; i < 16; ++i) USP_SNPRINTF(out + 2 * i, 3, "%02x", unsigned(bytes[i]));
}

/** The first 8 digits of the source commit, "00000000" for a build without
 *  one ("unknown"). */
inline void diagBuild(const char* commit, char* out) {
  uint8_t n = 0;
  while (n < 8 && ((commit[n] >= '0' && commit[n] <= '9') || (commit[n] >= 'a' && commit[n] <= 'f'))) ++n;
  const bool known = n == 8;
  for (n = 0; n < 8; ++n) out[n] = known ? commit[n] : '0';
  out[8] = 0;
}

/** Growth of a counter: `name` in the report, left out when there is none. */
template <size_t Size>
void diagGrowth(DiagText& out, const char (&name)[Size], uint32_t now, uint32_t before, bool& any) {
  if (now <= before) return;
  char text[Size];   // the name is in flash
  for (size_t i = 0; i < Size; ++i) text[i] = char(USP_TEXT_BYTE(name, i));
  out.add(PSTR("%s\"%s\":%lu"), any ? "," : "", text, (unsigned long)(now - before));
  any = true;
}

/** A list of counters by name, for example "fails":{"weather":2}. */
template <uint8_t Count, size_t Size>
void diagCounters(DiagText& out, const char* open, const char (&names)[Count][Size],
                  const uint16_t* now, const uint16_t* before) {
  const size_t start = out.used();
  bool any = false;
  out.add(open);
  for (uint8_t i = 0; i < Count; ++i) diagGrowth(out, names[i], now[i], before[i], any);
  out.add(PSTR("}"));
  if (!any || !out.fits()) out.cut(start);
}

inline void diagCrash(DiagText& out, const DiagData& d) {
  if (!d.crashed) return;
  out.add(PSTR(",\"crash\":{\"reason\":%u,\"up\":%lu"), unsigned(d.crash.code),
          (unsigned long)(d.crash.uptimeKnown ? d.crash.uptimeS : 0));
  if (d.crash.hasRegisters)
    out.add(PSTR(",\"cause\":%u,\"at\":\"%08lx\",\"data\":\"%08lx\""), unsigned(d.crash.exccause & 0xFF),
            (unsigned long)d.crash.epc1, (unsigned long)d.crash.excvaddr);
  if (d.crash.hasDetail) {
    out.add(PSTR(",\"trace\":["));
    for (unsigned i = 0; i < CRASH_TRACE_WORDS && d.crash.trace[i]; ++i)
      out.add(PSTR("%s\"%08lx\""), i ? "," : "", (unsigned long)d.crash.trace[i]);
    out.add(PSTR("]"));
  }
  out.add(PSTR("}"));
}

inline void diagFeatures(DiagText& out, uint16_t on) {
  bool any = false;
  out.add(PSTR(",\"on\":["));
  for (uint8_t i = 0; i < kDiagFeatureCount; ++i) {
    if (!(on >> i & 1)) continue;
    char name[sizeof kDiagFeatures[0]];
    for (size_t c = 0; c < sizeof name; ++c) name[c] = char(USP_TEXT_BYTE(kDiagFeatures[i], c));
    out.add(PSTR("%s\"%s\""), any ? "," : "", name);
    any = true;
  }
  out.add(PSTR("]"));
}

/** The hours without the server, the newest first, as many as leave `keep`
 *  bytes free for the Wi-Fi journal. */
inline void diagOffline(DiagText& out, const DiagData& d, size_t keep) {
  if (!d.hourCount) return;
  constexpr size_t kLongest = 32;   // one entry is never longer
  out.add(PSTR(",\"offline\":["));
  for (uint8_t i = d.hourCount; i-- && out.room() > keep + kLongest;) {
    const DiagHour& hour = d.hours[i];
    const uint32_t ago = d.epoch > hour.at ? (d.epoch - hour.at) / 3600 : 0;
    out.add(PSTR("%s[%lu,%u,%u,%u]"), i + 1 < d.hourCount ? "," : "", (unsigned long)ago,
            unsigned(hour.low), unsigned(hour.drops), unsigned(hour.starts));
  }
  out.add(PSTR("]"));
}

/** The newest lines of the Wi-Fi journal that still fit, the oldest first. */
inline void diagJournal(DiagText& out, const DiagData& d, size_t end) {
  constexpr unsigned kLine = 28;       // wifilog::kTextSize
  char text[kLine];
  unsigned first = d.lines;
  size_t size = end + 10;              // ,"log":[ and ]
  while (first) {
    d.line(first - 1, text, sizeof text);
    size += strlen(text) + 3;          // two quotes and a comma
    if (size > out.room()) break;
    --first;
  }
  if (first == d.lines) return;
  out.add(PSTR(",\"log\":["));
  for (unsigned i = first; i < d.lines; ++i) {
    d.line(i, text, sizeof text);
    out.add(PSTR("%s\"%s\""), i > first ? "," : "", text);
  }
  out.add(PSTR("]"));
}

/** The first part of a report: which panel, which program, the memory. */
inline void diagHead(DiagText& out, const DiagData& d, const char* model, const char* version,
                     const char* commit) {
  char id[33], build[9], start[sizeof kRestartNames[0]];
  diagHex(d.state.id, id);
  diagBuild(commit, build);
  for (size_t i = 0; i < sizeof start; ++i) start[i] = char(USP_TEXT_BYTE(restartName(d.start), i));
  constexpr uint32_t kLongestSec = 31UL * 86400;
  out.add(PSTR("{\"v\":1,\"id\":\"%s\",\"boot\":%lu,\"n\":%lu,\"sec\":%lu,\"up\":%lu"), id,
          (unsigned long)d.state.boot, (unsigned long)d.n,
          (unsigned long)(d.sec < kLongestSec ? d.sec : kLongestSec), (unsigned long)d.up);
  out.add(PSTR(",\"model\":\"%s\",\"fw\":\"%s\",\"build\":\"%s\",\"start\":\"%s\",\"starts\":%u,\"crashes\":%u"),
          model, version, build, start, unsigned(d.state.starts), unsigned(d.state.crashes));
  out.add(PSTR(",\"mem\":{\"free\":%lu,\"low\":%lu,\"block\":%lu,\"stack\":%lu}"), (unsigned long)d.free,
          (unsigned long)d.low, (unsigned long)d.block, (unsigned long)d.stack);
  out.add(PSTR(",\"alerts\":{\"all\":%lu,\"good\":%lu,\"memory\":%lu,\"late\":%lu}"),
          (unsigned long)(d.now.checks - d.before.checks), (unsigned long)(d.now.good - d.before.good),
          (unsigned long)(d.now.memory - d.before.memory), (unsigned long)d.lateMs);
}

/**
 * Write a report as JSON. What matters most comes first; the lists of hours
 * and Wi-Fi events at the end take the room that is left.
 *
 * @param size  room in `text`, at most kDiagReportMax + 1 is used.
 * @return its length, 0 when it does not fit.
 */
inline size_t writeDiagReport(const DiagData& d, const char* model, const char* version,
                              const char* commit, char* text, size_t size) {
  DiagText out(text, size < kDiagReportMax + 1 ? size : kDiagReportMax + 1);
  diagHead(out, d, model, version, commit);
  diagCrash(out, d);
  diagCounters(out, PSTR(",\"fails\":{"), kSourceNames, d.now.fails, d.before.fails);
  diagCounters(out, PSTR(",\"steps\":{"), kFailStepNames, d.now.steps, d.before.steps);
  if (d.now.unsent != d.before.unsent)
    out.add(PSTR(",\"unsent\":%u"), unsigned(uint16_t(d.now.unsent - d.before.unsent)));
  diagFeatures(out, d.on);
  constexpr size_t kWifi = 170, kJournal = 260;   // the longest "wifi" and about 10 lines
  diagOffline(out, d, kWifi + kJournal);
  const int rssi = d.rssi > 0 ? 0 : d.rssi < -127 ? -127 : d.rssi;
  out.add(PSTR(",\"wifi\":{\"rssi\":%d,\"ch\":%u,\"drops\":%lu,\"longest\":%lu,\"reason\":%u"), rssi,
          unsigned(d.channel), (unsigned long)(d.now.drops - d.before.drops),
          (unsigned long)d.longestSec, unsigned(d.reason));
  out.add(PSTR(",\"reordered\":%lu,\"lost\":%lu,\"skips\":%lu"),
          (unsigned long)(d.now.reordered - d.before.reordered),
          (unsigned long)(d.now.lost - d.before.lost), (unsigned long)(d.now.skips - d.before.skips));
  if (d.line) diagJournal(out, d, 2);
  out.add(PSTR("}}"));
  return out.fits() ? out.used() : 0;
}

/** What the answer of the server to a request means. */
enum class DiagAnswer : uint8_t {
  Taken,     // the server has it
  Refused,   // it will never take this one: the report is dropped
  Later      // no answer, or a reason that can go away: send it again
};
constexpr DiagAnswer diagAnswer(int status) {
  return status == 204                    ? DiagAnswer::Taken
         : status == 400 || status == 413 ? DiagAnswer::Refused
                                          : DiagAnswer::Later;
}

/** When the next report is made and when the one that waits is sent. All
 *  times are millis(); they start at 0, with the panel. */
class DiagTimer {
 public:
  /** @param waiting  a report from before the start waits in flash. */
  bool makeDue(uint32_t now, bool waiting) const {
    if (waiting || !quietOver(now)) return false;
    return !made_ || now - madeAt_ >= kDiagEveryMs;
  }
  /** Also for the request to delete the data on the server. */
  bool sendDue(uint32_t now) const { return quietOver(now) && (!pause_ || now - triedAt_ >= pause_); }
  void made(uint32_t now) {
    made_ = true;
    madeAt_ = now;
  }
  /** The next try after a failure comes in 15 minutes, 30 minutes, 1 hour,
   *  and then every hour. */
  void answered(uint32_t now, DiagAnswer answer) {
    triedAt_ = now;
    const bool failed = answer == DiagAnswer::Later;
    pause_ = !failed ? kDiagGapMs : failed_ ? pause_ * 2 : kDiagEveryMs;
    if (pause_ > kDiagLongestPauseMs) pause_ = kDiagLongestPauseMs;
    failed_ = failed;
  }
  /** The request was not sent, for example for lack of memory. That says
   *  nothing about the server, so the pauses do not grow. */
  void notSent(uint32_t now) {
    triedAt_ = now;
    pause_ = kDiagUnsentMs;
    failed_ = false;
  }
  /** The panel may have crashed while sending: no request for an hour, so
   *  that it cannot crash again and again. Call it at the start. */
  void holdOff() {
    pause_ = kDiagLongestPauseMs;
    failed_ = true;
  }
  /** The owner pressed a button: do not wait for the end of a long pause. */
  void hurry() {
    if (failed_) pause_ = 0;
    failed_ = false;
  }

 private:
  static bool quietOver(uint32_t now) { return now >= kDiagFirstMs; }
  uint32_t madeAt_ = 0, triedAt_ = 0, pause_ = 0;
  bool made_ = false, failed_ = false;
};

}  // namespace uspmini
