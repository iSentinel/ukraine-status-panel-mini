#pragma once
// Power status for the SvitloBot service (https://svitlobot.in.ua).
//
// SvitloBot tells the subscribers of a Telegram channel when the power at
// home goes off and on. A device in the home pings the service about once
// a minute while there is power:
//   http://api.svitlobot.in.ua/channelPing?channel_key=KEY
// When the pings stop, the service reports "no power" by itself after about
// 4 minutes. A device that keeps working without mains (on a UPS or a power
// bank) can say it at once, a single time:
//   http://api.svitlobot.in.ua/channelPingOff?channel_key=KEY
// and pings again when the power is back (FAQ 20 and 44 on the site).
//
// The panel can do this in three ways (SvitlobotMode):
//  - Panel: the panel itself is the sign of power. It pings while it works
//    and goes silent with the mains. For a panel without a UPS.
//  - Shelly: a Shelly meter in the home network is the sign of power. The
//    panel (and the router) run on a UPS; when the Shelly stops answering,
//    or reads no voltage, for the chosen time the panel sends "no power".
//  - Host: like Shelly, but the sign of power is any home device that
//    answers ping and runs only from the mains (a TV, a computer, a smart
//    plug). Works in every build, also without Shelly support.
//
// This file holds only the rules (no network code), so they can be tried on
// a computer: tests/test_svitlobot.cpp.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_SNPRINTF()

// The Shelly and SvitloBot diagnostics on the voltage and SvitloBot
// screens and in /api/status (ROADMAP 0.6.2, F03). 0 builds them out: the
// screens then look as in 0.6.1. NM-TV-154 builds have no room for them
// (owner's choice of 2026-12-17, platformio.ini). The counters below stay
// in every build: they take a few bytes and no screen space.
#ifndef USP_MINI_HOME_DIAG
#define USP_MINI_HOME_DIAG 1
#endif

namespace uspmini {

/** How the panel reports to SvitloBot. The numbers are stored in the
 *  settings file, so they must not change. */
enum class SvitlobotMode : uint8_t {
  Off = 0,      // nothing is sent
  Panel = 1,    // ping while the panel works
  Shelly = 2,   // ping while the Shelly sees mains, "no power" when it does not
  Host = 3,     // ping while a home device answers ping, "no power" when it does not
};
constexpr uint8_t kSvitlobotModeCount = 4;

/** Room for the channel key, with its end mark. */
constexpr size_t kSvitlobotKeySize = 33;

/** "No power" is sent after this many seconds without mains (Shelly mode).
 *  The default is 2 minutes: a Shelly that restarts after its own firmware
 *  update can be silent for up to a minute. */
constexpr uint16_t kSvitlobotOffMinSec = 60;
constexpr uint16_t kSvitlobotOffMaxSec = 300;
constexpr uint16_t kSvitlobotOffDefaultSec = 120;

/** One ping a minute. The service allows at most 2 pings in 45 seconds per
 *  channel, so a failed request is also repeated only after a minute. */
constexpr uint32_t kSvitlobotPingMs = 60000;

/** A Shelly reading below this voltage means "no mains" (the same limit as
 *  VoltageLevel::None in MiniShelly.h). */
constexpr float kMainsMinVolts = 50.0f;

/** "No power" also needs this many failed Shelly checks in a row, so one
 *  long pause of the panel (a slow download) is never taken for an outage. */
constexpr uint8_t kMainsBadChecks = 3;

/** A check older than this says nothing any more: the mains state becomes
 *  "Unknown" (nothing is sent), not "On". Checks normally come every 15 s,
 *  or every 60 s during an outage, so 3 minutes means they have stopped. */
constexpr uint32_t kMainsStaleMs = 180000;

/** The service takes at most 2 requests in 45 seconds per channel. */
constexpr uint32_t kSvitlobotQuotaMs = 45000;

/** True for a mode number the settings may hold. */
inline bool validSvitlobotMode(int mode) {
  return mode >= 0 && mode < kSvitlobotModeCount;
}

/** True for an accepted "no power" delay in seconds. */
inline bool validSvitlobotOffSec(int sec) {
  return sec >= kSvitlobotOffMinSec && sec <= kSvitlobotOffMaxSec;
}

/**
 * True for a channel key the panel can send: 4 to 32 Latin letters, digits,
 * "-" or "_". These characters need no escaping in an address.
 */
inline bool validSvitlobotKey(const char* key) {
  if (!key) return false;
  const size_t size = strlen(key);
  if (size < 4 || size >= kSvitlobotKeySize) return false;
  for (const char* p = key; *p; ++p) {
    const bool letter = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z');
    const bool digit = *p >= '0' && *p <= '9';
    if (!letter && !digit && *p != '-' && *p != '_') return false;
  }
  return true;
}

/**
 * The request address.
 *
 * A ping carries the labels of FAQ 44, so the channel's detailed status
 * shows which device pings: "device" is "e-" (ESP) and 8 hex digits of the
 * chip number, "model" names the board and "app" the firmware ("%20" is a
 * space). "No power" carries only the key.
 *
 * @param key     channel key (validSvitlobotKey())
 * @param off     true: "no power" (channelPingOff), false: a ping
 * @param chipId  chip number of the panel
 * @param model   board name without spaces, for example "SmallTV-Ultra"
 * @param version firmware version, for example "0.5.1"
 * @return false when the address does not fit in `out`
 */
template<size_t ModelSize, size_t VersionSize>
constexpr size_t svitlobotUrlCapacity(const char (&)[ModelSize], const char (&)[VersionSize]) {
  return sizeof("http://api.svitlobot.in.ua/channelPing?channel_key="
                "&device=e-00000000&model=&app=USP%20Mini%20")
      + kSvitlobotKeySize - 1 + ModelSize - 1 + VersionSize - 1;
}

inline bool svitlobotUrl(const char* key, bool off, uint32_t chipId,
                         const char* model, const char* version,
                         char* out, size_t size) {
  // The address and the formats stay in flash (USP_SNPRINTF).
#define USP_SVITLOBOT_BASE "http://api.svitlobot.in.ua/"
  int n;
  if (off) {
    n = USP_SNPRINTF(out, size, USP_SVITLOBOT_BASE "channelPingOff?channel_key=%s", key);
  } else {
    n = USP_SNPRINTF(out, size,
                     USP_SVITLOBOT_BASE "channelPing?channel_key=%s&device=e-%08lx&model=%s"
                     "&app=USP%%20Mini%%20%s",
                     key, (unsigned long)chipId, model, version);
  }
#undef USP_SVITLOBOT_BASE
  return n > 0 && size_t(n) < size;
}

/** What the panel believes about the mains. */
enum class Mains : uint8_t {
  Unknown,  // not seen yet since the start (or since a settings change)
  On,
  Off,
};

/**
 * Follows the mains through the checks of a Shelly or of a device that
 * answers ping (Shelly and Host modes).
 *
 * "Off" needs both: no good check for `offMs`, and kMainsBadChecks failed
 * checks in a row. Before the first good check after a start the state stays
 * "Unknown": the panel then sends nothing, and the service decides by itself.
 * This keeps a restart of the panel from ever sending a false "no power".
 *
 * When no check came for kMainsStaleMs (the checks stopped), the state is
 * "Unknown" as well: an old good check never keeps saying "power on". After
 * such a pause the failed checks are counted from zero again.
 */
class MainsWatch {
 public:
  /** Forget everything (new Shelly settings or a new mode). */
  void reset() { *this = MainsWatch{}; }

  /**
   * Record one check.
   * @param mains true when the Shelly answered with kMainsMinVolts or more,
   *              or the device answered ping
   * @param now   millis() of the check
   */
  void note(bool mains, uint32_t now) {
    if (seen_ && uint32_t(now - checkAt_) >= kMainsStaleMs) bad_ = 0;  // a pause
    checkAt_ = now;
    checked_ = true;
    if (mains) {
      goodAt_ = now;
      bad_ = 0;
      seen_ = true;
    } else if (bad_ < 255) {
      ++bad_;
    }
  }

  /** The mains state at `now`, with "no power" after `offMs`. */
  Mains state(uint32_t now, uint32_t offMs) const {
    if (!seen_ || uint32_t(now - checkAt_) >= kMainsStaleMs) return Mains::Unknown;
    if (bad_ >= kMainsBadChecks && uint32_t(now - goodAt_) >= offMs)
      return Mains::Off;
    return Mains::On;   // a short pause of the Shelly is not an outage
  }

  /** True after the first check, good or not (for the diagnostics). */
  bool checked() const { return checked_; }

  /** millis() of the last check, good or not; see checked(). */
  uint32_t checkAt() const { return checkAt_; }

 private:
  uint32_t goodAt_ = 0;  // millis() of the last good check
  uint32_t checkAt_ = 0; // millis() of the last check, good or not
  uint8_t bad_ = 0;      // failed checks in a row
  bool seen_ = false;    // a good check happened
  bool checked_ = false; // any check happened
};

/**
 * Remembers since when the mains is in its present state, for the length
 * ("3 h 12 min") and the start ("since 11:14") on the screen.
 *
 * The length is exact only after the panel saw the change itself (on to
 * off or back). Before that it is the time since the panel first learned
 * the state, so the real length is that or more: exact() is false then.
 */
class MainsSince {
 public:
  /** Record the present state; call it often (every loop). */
  void update(Mains mains, uint32_t now) {
    if (mains == state_) {
      grow(now);
      return;
    }
    // A change between "on" and "off" seen by the panel starts an exact count.
    exact_ = state_ != Mains::Unknown && mains != Mains::Unknown;
    state_ = mains;
    at_ = now;
    minutes_ = 0;
  }

  /** Whole minutes in the present state (0 while it is not known). */
  uint32_t minutes() const { return state_ == Mains::Unknown ? 0 : minutes_; }

  /** False when the state may have begun before the panel saw it. */
  bool exact() const { return exact_; }

 private:
  // Add the whole minutes that passed; safe when millis() starts from zero
  // again (about every 49 days) as long as update() runs each minute.
  void grow(uint32_t now) {
    const uint32_t passed = uint32_t(now - at_) / 60000u;
    minutes_ += passed;
    at_ += passed * 60000u;
  }

  uint32_t at_ = 0;       // millis() of the start of the current minute
  uint32_t minutes_ = 0;  // whole minutes in the present state
  Mains state_ = Mains::Unknown;
  bool exact_ = false;
};

/** From this length on the screen shows whole hours only ("126 h"). */
constexpr uint32_t kMainsHoursOnlyMin = 100u * 60u;

/** From this length on the screen shows whole days only ("417 d"), so the
 *  large digits fit the card up to the largest length the panel counts. */
constexpr uint32_t kMainsDaysOnlyMin = 10000u * 60u;

/** The length of a mains state, in the parts the screen shows. */
struct MainsLength {
  uint32_t days;     // whole days
  uint32_t hours;    // whole hours
  uint8_t minutes;   // minutes above the whole hours, 0 to 59
  bool showDays;     // from kMainsDaysOnlyMin on, alone: "417 d"
  bool showHours;    // from one hour on: "3 h 12 min", "126 h"
  bool showMinutes;  // below kMainsHoursOnlyMin: "47 min"
};

/** Split `minutes` into the parts to show. */
inline MainsLength mainsLength(uint32_t minutes) {
  const bool days = minutes >= kMainsDaysOnlyMin;
  return {minutes / 1440, minutes / 60, uint8_t(minutes % 60), days,
          minutes >= 60 && !days, minutes < kMainsHoursOnlyMin};
}

/** From this age on, formatShortAge() counts in days, not hours. */
constexpr uint32_t kAgeDaysFromSec = 48u * 3600u;

/**
 * Write how long ago something happened, in one unit only, rounded down:
 * seconds below a minute ("12 S"), minutes below an hour ("5 MIN"), hours
 * below two days ("30 H"), then days ("3 D"). Short enough for one line of
 * the diagnostics, also after the longest outage.
 *
 * The callers count `sec` from millis() in 32 bits, so an age is right
 * only below about 49.7 days; after that it starts again from zero.
 *
 * @param sec   seconds that passed
 * @param words the units: seconds, minutes, hours and days, in that order
 */
inline void formatShortAge(char* out, size_t size, uint32_t sec,
                           const char* const words[4]) {
  if (sec < 60)
    USP_SNPRINTF(out, size, "%u %s", unsigned(sec), words[0]);
  else if (sec < 3600)
    USP_SNPRINTF(out, size, "%u %s", unsigned(sec / 60), words[1]);
  else if (sec < kAgeDaysFromSec)
    USP_SNPRINTF(out, size, "%u %s", unsigned(sec / 3600), words[2]);
  else
    USP_SNPRINTF(out, size, "%lu %s", (unsigned long)(sec / 86400), words[3]);
}

/** The request to send now. */
enum class SvitlobotSend : uint8_t { None, Ping, PingOff };

/**
 * Decides when to ping and when to send "no power".
 *
 *  - Mains on: a ping at once, then every kSvitlobotPingMs.
 *  - Mains off: "no power" at once, and only once. A failed one is repeated
 *    every kSvitlobotPingMs until the service takes it.
 *  - Unknown: nothing.
 * When the power comes back the first ping goes out at once.
 *
 * Never more than 2 requests in kSvitlobotQuotaMs (the service's limit),
 * also when the state changes back and forth. After "too many requests"
 * (HTTP 429) the next request waits a whole kSvitlobotPingMs.
 */
class SvitlobotSender {
 public:
  /**
   * Forget what was sent (new mode or device). With `sameKey` the times of
   * the last requests stay, so saving the settings again cannot break the
   * limit of the same channel.
   */
  void reset(bool sameKey = false) {
    const SvitlobotSender old = *this;
    *this = SvitlobotSender{};
    if (!sameKey) return;
    lastAt_ = old.lastAt_;
    prevAt_ = old.prevAt_;
    count_ = old.count_;
    slowDown_ = old.slowDown_;
    // The diagnostics of the same channel stay too.
    acceptedAt_ = old.acceptedAt_;
    accepted_ = old.accepted_;
    fails_ = old.fails_;
  }

  /** What to send at `now` for the mains state `mains`. */
  SvitlobotSend due(Mains mains, uint32_t now) const {
    if (mains == Mains::Unknown) return SvitlobotSend::None;
    const SvitlobotSend want =
        mains == Mains::On ? SvitlobotSend::Ping : SvitlobotSend::PingOff;
    if (want == SvitlobotSend::PingOff && offDone_) return SvitlobotSend::None;
    if (!allowed(now)) return SvitlobotSend::None;
    // The state changed since the last request: send at once.
    if (!tried_ || last_ != want) return want;
    return uint32_t(now - lastAt_) >= kSvitlobotPingMs ? want
                                                       : SvitlobotSend::None;
  }

  /**
   * Record a request: what it was, whether the service took it, when, and
   * the HTTP status (429: the service asks to slow down).
   */
  void sent(SvitlobotSend what, bool ok, uint32_t now, int status = 0) {
    tried_ = true;
    last_ = what;
    prevAt_ = lastAt_;
    lastAt_ = now;
    if (count_ < 2) ++count_;
    slowDown_ = status == 429;
    // A ping starts a new "power on" time: the next outage needs its own
    // "no power" again.
    offDone_ = what == SvitlobotSend::PingOff && ok;
    // Diagnostics: when the service last took a request, and how many
    // requests in a row it did not take since then (not kept in builds
    // without the diagnostics).
    if (!USP_MINI_HOME_DIAG) return;
    if (ok) {
      acceptedAt_ = now;
      accepted_ = true;
      fails_ = 0;
    } else if (fails_ < 255) {
      ++fails_;
    }
  }

  /** The last request sent (None before the first one). */
  SvitlobotSend last() const { return last_; }

  /** millis() of the last request. */
  uint32_t lastAt() const { return lastAt_; }

  /** True once the service took a request (for the diagnostics). */
  bool accepted() const { return accepted_; }

  /** millis() of the last request the service took; see accepted(). */
  uint32_t acceptedAt() const { return acceptedAt_; }

  /** Requests in a row the service did not take (0 after a taken one). */
  uint8_t fails() const { return fails_; }

 private:
  /** True when one more request keeps within the service's limits. */
  bool allowed(uint32_t now) const {
    if (slowDown_ && uint32_t(now - lastAt_) < kSvitlobotPingMs) return false;
    // Two requests already: the older one must be kSvitlobotQuotaMs ago.
    return count_ < 2 || uint32_t(now - prevAt_) >= kSvitlobotQuotaMs;
  }

  uint32_t lastAt_ = 0;    // millis() of the last request
  uint32_t prevAt_ = 0;    // millis() of the request before it
  uint8_t count_ = 0;      // requests remembered (0, 1 or 2)
  bool slowDown_ = false;  // the last answer was 429 "too many requests"
  SvitlobotSend last_ = SvitlobotSend::None;
  bool tried_ = false;
  bool offDone_ = false;   // the service took "no power" for this outage
  uint32_t acceptedAt_ = 0;  // millis() of the last request taken
  bool accepted_ = false;    // a request was taken
  uint8_t fails_ = 0;        // requests in a row not taken
};

/** What the SvitloBot screen knows about the source of the mains state. */
enum class SourceLine : uint8_t {
  Plain,       // only the source: no check is expected (panel, off) or all is well
  NotChecked,  // a Shelly or ping device is set, but not checked yet
  Late,        // the last check is kSourceLateSec or more ago
};

/** The source is checked every 15 s, or every minute during an outage, so
 *  a check older than this means the checks are late. */
constexpr uint32_t kSourceLateSec = 120;

/**
 * The source line for the mode `mode`, the checks in `watch` and `now`.
 * The panel itself is never "checked": it simply works.
 */
inline SourceLine sourceLine(SvitlobotMode mode, const MainsWatch& watch,
                             uint32_t now) {
  if (mode != SvitlobotMode::Shelly && mode != SvitlobotMode::Host)
    return SourceLine::Plain;
  if (!watch.checked()) return SourceLine::NotChecked;
  return uint32_t(now - watch.checkAt()) / 1000 >= kSourceLateSec
             ? SourceLine::Late : SourceLine::Plain;
}

/** What the SvitloBot screen knows about the last report. */
enum class ReportLine : uint8_t {
  NeverSent,     // nothing sent and nothing taken yet
  WaitingToSend, // nothing sent since the settings were saved, but the
                 // same channel took a report before (its age is shown)
  Sent,          // the last report was taken: how long ago it was sent
  Accepted,      // the last report was not taken: when the last one was
  NoneAccepted,  // reports were sent, the service took none of them
};

/**
 * The middle line for the reports in `sender` and the HTTP code `http` of
 * the last one. Saving the settings with the same key forgets the last
 * request but keeps the last report taken (SvitlobotSender::reset()).
 */
inline ReportLine reportLine(const SvitlobotSender& sender, int http) {
  if (sender.last() == SvitlobotSend::None)
    return sender.accepted() ? ReportLine::WaitingToSend : ReportLine::NeverSent;
  if (http == 200) return ReportLine::Sent;
  return sender.accepted() ? ReportLine::Accepted : ReportLine::NoneAccepted;
}

/** What the one line about the service at the bottom of the SvitloBot
 *  screen says. */
enum class ServiceNote : uint8_t {
  None,           // SvitloBot is off: no line
  SourceWaiting,  // the Shelly or ping device was not checked yet
  SourceLate,     // its last check is kSourceLateSec or more ago
  NotSent,        // no report was sent yet
  WaitingToSend,  // nothing sent since the settings were saved
  Accepted,       // the service took the last report
  RateLimited,    // the service asks to slow down (HTTP 429)
  CheckKey,       // the service does not know the channel key
  Unreachable,    // no answer from the service
  ServiceError,   // any other answer
};

/** Why the service did not take the last report, by its HTTP code. */
inline ServiceNote reportProblem(int http) {
  if (http == 429) return ServiceNote::RateLimited;
  if (http == 400 || http == 401 || http == 403 || http == 404)
    return ServiceNote::CheckKey;
  return http <= 0 ? ServiceNote::Unreachable : ServiceNote::ServiceError;
}

/**
 * The line about the service. A problem with the source of the mains
 * state comes first (only in builds with the diagnostics), then the last
 * report and the answer of the service to it.
 *
 * @param mode   how the panel reports to SvitloBot
 * @param watch  the checks of the Shelly or ping device
 * @param sender the reports sent
 * @param http   HTTP code of the answer to the last report
 * @param now    millis()
 */
inline ServiceNote serviceNote(SvitlobotMode mode, const MainsWatch& watch,
                               const SvitlobotSender& sender, int http,
                               uint32_t now) {
  if (mode == SvitlobotMode::Off) return ServiceNote::None;
  if (USP_MINI_HOME_DIAG) {
    const SourceLine source = sourceLine(mode, watch, now);
    if (source == SourceLine::NotChecked) return ServiceNote::SourceWaiting;
    if (source == SourceLine::Late) return ServiceNote::SourceLate;
  }
  switch (reportLine(sender, http)) {
    case ReportLine::NeverSent: return ServiceNote::NotSent;
    case ReportLine::WaitingToSend: return ServiceNote::WaitingToSend;
    case ReportLine::Sent: return ServiceNote::Accepted;
    default: return reportProblem(http);
  }
}

/** How the line about the service looks. */
enum class NoteTone : uint8_t {
  Good,     // all is well: a green dot
  Plain,    // nothing to worry about yet
  Problem,  // the owner should look: the warning colour
};

/** The look of the line `note`. */
inline NoteTone noteTone(ServiceNote note) {
  if (note == ServiceNote::Accepted) return NoteTone::Good;
  if (note == ServiceNote::NotSent || note == ServiceNote::WaitingToSend ||
      note == ServiceNote::None)
    return NoteTone::Plain;
  return NoteTone::Problem;
}

/** From this length on the start is shown with its date ("21.12 11:13"),
 *  not only the time of day. */
constexpr uint32_t kMainsStartDateMin = 24u * 60u;

/**
 * Unix time when the present mains state began, or 0 when the screen
 * cannot tell it: the clock is not set, or the length reaches back before
 * the zero of the clock.
 *
 * @param clock   true when the panel knows the time
 * @param now     Unix time now
 * @param minutes length of the present state (MainsSince::minutes())
 */
inline int64_t mainsStartEpoch(bool clock, int64_t now, uint32_t minutes) {
  const int64_t start = now - int64_t(minutes) * 60;
  return clock && start > 0 ? start : 0;
}

/** Short English name of a mains state, for /api/status. */
inline const char* mainsName(Mains mains) {
  switch (mains) {
    case Mains::On: return "power on";
    case Mains::Off: return "power off";
    default: return "waiting";
  }
}

/** Short English name of a request, for /api/status. */
inline const char* svitlobotSendName(SvitlobotSend what) {
  switch (what) {
    case SvitlobotSend::Ping: return "ping";
    case SvitlobotSend::PingOff: return "ping off";
    default: return "";
  }
}
}  // namespace uspmini
