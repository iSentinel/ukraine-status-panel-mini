#include "Clock.h"
#include "Platform.h"
#include "config.h"
#include "SunTimes.h"
#include "MiniZoneOffset.h"
#include "MiniWorldClock.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash

static char* tzRoom();   // see below: room for second-clock zone switches
static String            s_armedTz;          // last tzPosix armed (clockReapply re-arms only on change)
static bool              s_ntpStarted = false; // SNTP has been started for a clock consumer
static volatile uint32_t s_lastSyncMs = 0;   // millis() of the last successful SNTP sync
static volatile bool     s_haveSync   = false;

// Night-mode state machine (driven by clockService, read by the getters).
static bool     s_nightLatched = false;      // confirmed this window -> stay dimmed till morning
static bool     s_nightActive  = false;      // effective "dim the screen now"
static bool     s_nightHeld    = false;      // in the window but waiting for a fresh NTP sync
static uint32_t s_lastResyncMs = 0;          // last forced re-arm while held (0 = none this window)

// Fired from the platform SNTP notification whenever NTP sets the clock. This is
// the "NTP was just reachable" signal that lets us trust the clock for night mode.
static void onNtpSync() {
  s_lastSyncMs = millis();
  s_haveSync   = true;
}

// Pure window predicate (minutes since local midnight). Handles a window that
// wraps midnight (start > end). An empty window (start == end) is never active.
//   start < end : [start, end)              e.g. 09:00..17:00
//   start > end : [start, 24h) ∪ [0, end)   e.g. 22:00..07:00
static bool nightWindowContains(int now, int start, int end) {
  if (start == end) return false;
  if (start < end)  return now >= start && now < end;
  return now >= start || now < end;
}

void clockBegin(const Settings& s) {
  platformOnTimeSync(onNtpSync);            // register before the first sync can land
  const char* tz = s.clock.tzPosix.length() ? s.clock.tzPosix.c_str() : "UTC0";
  platformTimeBegin(tz, NTP_SERVER1, NTP_SERVER2);
  s_armedTz = s.clock.tzPosix;
  s_ntpStarted = true;
  // Reserve the room for zone switches of the second clock and the world
  // clocks now, while memory is still in one piece, instead of later
  // between the HTTPS buffers.
  bool other = s.clock.clock2Posix[0] != 0;
#if USP_MINI_WORLD_CLOCK
  other = other || uspmini::worldClockCount(s.clock.worldClocks) > 0;
#endif
  if (other) tzRoom();
}

static time_t  s_sunAt = (time_t)-1;   // second of the cached sun level (see clockSunSteps)
// Remembered offsets of the second clock and the world clocks (see clockNowIn).
static uspmini::ZoneOffsets s_zoneOffsets;
void clockReapply(const Settings& s) {
  s_sunAt = (time_t)-1;
  s_zoneOffsets.forget();   // the zone rules may have changed
  // Starting the lwIP SNTP client is a permanent heap allocation, so it is
  // started once and restarted only when the timezone changes.
  if (!s_ntpStarted || s.clock.tzPosix != s_armedTz) clockBegin(s);
}

void clockForceResync(const Settings& s) {
  const char* tz = s.clock.tzPosix.length() ? s.clock.tzPosix.c_str() : "UTC0";
  platformTimeBegin(tz, NTP_SERVER1, NTP_SERVER2);   // re-arm SNTP -> fresh query
}

bool clockSynced() { return platformTimeValid(); }

bool clockTrusted() {
  // The clock is believed correct only if NTP set it within the trust window.
  return s_haveSync && platformTimeValid() &&
         (uint32_t)(millis() - s_lastSyncMs) <= NIGHT_NTP_TRUST_MS;
}

bool clockNow(struct tm& out) {
  if (!platformTimeValid()) return false;
  time_t now = time(nullptr);
  localtime_r(&now, &out);
  return true;
}

// Room for the TZ value. The panel's TZ value is set once to this length, and
// later zone switches are written into that same memory. newlib's setenv()
// puts a longer value into new memory and never frees the old one, so
// switching the zone with setenv() would lose about 40 bytes every time.
static const size_t kTzRoom = 80;

// The TZ value's memory, at least kTzRoom bytes, holding the panel's own
// rule. Set up on first use, and again if the clock code replaced the TZ
// value with new memory. Returns nullptr when TZ is not set or its rule is
// too long to keep.
static char* tzRoom() {
  static char* room = nullptr;
  const char* current = getenv("TZ");
  if (room && current == room) return room;
  char home[kTzRoom];
  if (!current || strlcpy(home, current, sizeof(home)) >= sizeof(home)) return nullptr;
  char pad[kTzRoom];
  memset(pad, 'X', sizeof(pad) - 1);
  pad[sizeof(pad) - 1] = 0;
  if (setenv("TZ", pad, 1) != 0) return nullptr;   // one-time allocation
  room = getenv("TZ");
  if (!room) return nullptr;
  strlcpy(room, home, kTzRoom);   // put the panel's own rule back
  tzset();
  return room;
}

// UTC offset of a POSIX TZ rule at `now`, in seconds. The C library knows
// one time zone at a time (the TZ value), so the rule is written in for one
// conversion and the panel's own rule is put back. Returns false when that
// cannot be done safely.
static bool zoneOffset(const char* posix, time_t now, long& offset) {
  char* tz = tzRoom();
  if (!tz || strlen(posix) >= kTzRoom) return false;
  char home[kTzRoom];
  strlcpy(home, tz, sizeof(home));
  strlcpy(tz, posix, kTzRoom);
  tzset();
  struct tm there, utc;
  localtime_r(&now, &there);
  gmtime_r(&now, &utc);
  strlcpy(tz, home, kTzRoom);
  tzset();
  offset = uspmini::tmOffset(there, utc);
  return true;
}

// Local time in another time zone, given as a POSIX TZ rule ("CST-8").
// Each zone switch makes tzset() copy the rule again, so each zone's offset
// is worked out once per quarter hour of UTC and kept (MiniZoneOffset.h);
// in between it is plain arithmetic. `posix` must be a rule kept in the
// settings: its place there tells the zones apart.
bool clockNowIn(const char* posix, struct tm& out) {
  if (!posix || !posix[0] || !platformTimeValid()) return false;
  const time_t now = time(nullptr);
  long offset = 0;
  if (!s_zoneOffsets.get(posix, now, offset, zoneOffset)) return false;
  const time_t shifted = now + offset;
  gmtime_r(&shifted, &out);
  return true;
}

void clockService(const Settings& s) {
  if (!s.clock.nightEnabled) {
    s_nightLatched = s_nightActive = s_nightHeld = false;
    s_lastResyncMs = 0;
    return;
  }
  struct tm t;
  bool inWindow = clockNow(t) &&
      nightWindowContains(t.tm_hour * 60 + t.tm_min,
                          (int)s.clock.nightStartMin, (int)s.clock.nightEndMin);
  if (!inWindow) {
    // Out of the window: reset so the next night re-checks trust from scratch.
    s_nightLatched = s_nightActive = s_nightHeld = false;
    s_lastResyncMs = 0;
    return;
  }
  if (s_nightLatched) {          // already confirmed this window -> stay dimmed till morning
    s_nightActive = true;
    s_nightHeld   = false;
    return;
  }
  if (clockTrusted()) {          // fresh, trusted clock -> switch on and latch for the window
    s_nightLatched = true;
    s_nightActive  = true;
    s_nightHeld    = false;
    return;
  }
  // In the window but the clock is not freshly confirmed: assume it may be wrong,
  // keep the screen on, and re-arm SNTP (immediately on entry, then every
  // NIGHT_NTP_RESYNC_MS) until a fresh sync lands or the window ends.
  s_nightActive = false;
  s_nightHeld   = true;
  if (s_lastResyncMs == 0 || (uint32_t)(millis() - s_lastResyncMs) >= NIGHT_NTP_RESYNC_MS) {
    s_lastResyncMs = millis() | 1;   // never store 0 (0 means "none this window")
    clockForceResync(s);
  }
}

// ---- sun schedule -----------------------------------------------------------
static SunCache s_sunCache;   // today's sunrise and sunset (SunTimes.h)

// Today's sun times at the place of the weather, or null when they are not
// known: no location, or the clock was never set by NTP since boot.
static const SunTimes* sunAtPlace(const ClockSettings& c, struct tm& local) {
  if (!s_haveSync) return nullptr;
  if (c.lat == 0.0f && c.lon == 0.0f) return nullptr;
  if (!platformTimeValid()) return nullptr;
  // One reading of the clock for both, so the offset cannot be off by a
  // minute when the minute changes between two reads.
  time_t now = time(nullptr);
  localtime_r(&now, &local);
  struct tm utc;
  gmtime_r(&now, &utc);
  return &sunCacheGet(s_sunCache, c.lat, c.lon, local.tm_year + 1900,
                      local.tm_mon + 1, local.tm_mday, sunUtcOffsetMin(local, utc));
}

// The same for the brightness schedule, which also needs to be switched on
// (otherwise the screen keeps its normal brightness, like night mode does).
static const SunTimes* sunToday(const Settings& s, struct tm& local) {
  return s.clock.sunEnabled ? sunAtPlace(s.clock, local) : nullptr;
}

bool clockSunToday(const ClockSettings& c, SunTimes& out) {
  struct tm l;
  const SunTimes* t = sunAtPlace(c, l);
  if (!t) return false;
  out = *t;
  return true;
}

// The loop asks every pass; the level only changes once a second, so it is
// worked out once a second (clockReapply forgets it when settings change).
static uint8_t s_sunHigh = 0, s_sunOut = 0;

bool clockSunSteps(const Settings& s, uint8_t highSteps, uint8_t& steps) {
  if (!s.clock.sunEnabled) return false;
  time_t sec = time(nullptr);
  if (s_sunAt == sec && s_sunHigh == highSteps) { steps = s_sunOut; return true; }
  struct tm l;
  const SunTimes* t = sunToday(s, l);
  if (!t) return false;
  SunFade f = {brightnessSteps(s.clock.sunLow), highSteps, s.clock.sunRise, s.clock.sunSet};
  steps = sunLevel(*t, l.tm_hour * 3600 + l.tm_min * 60 + l.tm_sec, f);
  s_sunAt = sec; s_sunHigh = highSteps; s_sunOut = steps;
  return true;
}

bool clockSunText(const Settings& s, char* buf, size_t n) {
  struct tm l;
  const SunTimes* t = sunToday(s, l);
  if (!t) return false;
  sunTimesText(*t, buf, n);
  return true;
}

#if USP_SQUARE_SCREEN
// Asked from the curtain: it counts until the night mode of the settings
// switches the next time.
static bool s_nightAsked = false, s_nightWish = false, s_nightThen = false;

void clockAskNight(bool on) {
  s_nightAsked = true;
  s_nightWish = on;
  s_nightThen = s_nightActive;
}
bool clockNightActive() {
  if (s_nightThen != s_nightActive) s_nightAsked = false;
  return s_nightAsked ? s_nightWish : s_nightActive;
}
#else
bool clockNightActive() { return s_nightActive; }
#endif
bool clockNightHeld()   { return s_nightHeld; }

String clockTimeStr() {
  struct tm t;
  if (!clockNow(t)) return String();
  char b[60];
  USP_SNPRINTF(b, sizeof(b), "%04d-%02d-%02d %02d:%02d:%02d",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,t.tm_sec);
  return String(b);
}
