// Platform.cpp — the few things that need a real definition (not header-inline)
// but are still core-specific. Keeps the per-chip SNTP callback wiring out of the
// feature code, same as the inline shims in Platform.h.
// ESP8266 only; the ESP32-C2 versions are in Platform_esp32.cpp.
#if defined(ARDUINO_ARCH_ESP8266)
#include "Platform.h"
#include "config.h"
#include "CrashRecord.h"
#include "WifiLog.h"
#include "ClosedConnections.h"

#include <coredecls.h>
#include <lwip/priv/tcp_priv.h>   // the library's list of connections and its clock

static void (*s_syncCb)() = nullptr;
// settimeofday_cb fires whenever the clock is set; from_sntp distinguishes an
// SNTP update (what we care about) from a manual settimeofday (which we never do).
static void sntpSyncNotify(bool from_sntp) {
  if (from_sntp && s_syncCb) s_syncCb();
}

void platformOnTimeSync(void (*cb)()) {
  s_syncCb = cb;
  settimeofday_cb(sntpSyncNotify);
}

// ---- closed connections -----------------------------------------------------
// True when the panel has closed the connection and lwIP waits for the other
// side. The core clears callback_arg when it lets go of a connection
// (ClientContext::close(), core 3.1.2), so one still in use is never taken.
// lwIP itself ends the later states: FIN_WAIT_2 after 20 s, TIME_WAIT when
// more than five wait.
static bool waitsForOtherSide(const tcp_pcb& c) {
  return !c.callback_arg &&
         (c.state == FIN_WAIT_1 || c.state == CLOSING || c.state == LAST_ACK);
}

// Runs in the main loop. lwIP works only while the loop waits or yields, so
// its list does not change here except by tcp_abort().
void platformDropClosedConnections() {
  closedconn::dropSilent(tcp_active_pcbs, tcp_ticks, closedconn::kSilentMs / TCP_SLOW_INTERVAL,
                         waitsForOtherSide, tcp_abort);
}

// ---- quick restart counter --------------------------------------------------
// Two RTC user words at QUICK_BOOT_WORD: a magic value and the count. They lie
// in the free words 32..75, clear of the OTA hand-off (0..31) and of the crash
// record (76..100). After a power cut the words hold random data, so the
// magic check makes the count start again.
static const uint32_t QUICK_BOOT_WORD  = 40;
static const uint32_t QUICK_BOOT_MAGIC = 0x51424331;   // "QBC1"
static_assert(QUICK_BOOT_WORD >= 32 && QUICK_BOOT_WORD + 2 <= CRASH_RTC_WORD,
              "quick boot counter must stay in the free RTC words");

// Reset reasons that count as a quick restart: the panel restarted itself.
static bool selfRestart(uint32_t reason) {
  return reason == REASON_WDT_RST || reason == REASON_EXCEPTION_RST ||
         reason == REASON_SOFT_WDT_RST || reason == REASON_SOFT_RESTART;
}

uint8_t platformQuickBootCount() {
  uint32_t w[2] = {0, 0};
  ESP.rtcUserMemoryRead(QUICK_BOOT_WORD, w, sizeof(w));
  const rst_info* info = ESP.getResetInfoPtr();
  const bool counts = info && selfRestart(info->reason);
  const uint32_t count = !counts ? 0 : (w[0] == QUICK_BOOT_MAGIC && w[1] < 255) ? w[1] + 1 : 1;
  w[0] = QUICK_BOOT_MAGIC;
  w[1] = count;
  ESP.rtcUserMemoryWrite(QUICK_BOOT_WORD, w, sizeof(w));
  return uint8_t(count);
}

void platformQuickBootClear() {
  uint32_t w[2] = {QUICK_BOOT_MAGIC, 0};
  ESP.rtcUserMemoryWrite(QUICK_BOOT_WORD, w, sizeof(w));
}

// ---- Wi-Fi event journal ----------------------------------------------------
// 33 RTC user words after the quick restart counter and spare word 42: 43..75, ending
// just before the crash record (76). The checks below keep it that way.
// The core refuses a read or write only outside the 128 user words, which
// the check rules out; a failed read still gives 0 (an empty journal).
// The Wi-Fi events of the ESP8266 run only where the loop gives way (yield,
// delay, network waits). add() has no such point, so one journal change is
// never cut by another. A reset between the two words of one change loses
// that one event at most (WifiLog.h, add()).
// Word 42 (QUICK_BOOT_WORD + 2) stays free, a spare word for a later
// value that must survive a restart.
static const uint32_t WIFI_LOG_WORD = QUICK_BOOT_WORD + 3;
static_assert(WIFI_LOG_WORD >= 32 && WIFI_LOG_WORD + wifilog::kWords <= CRASH_RTC_WORD,
              "the Wi-Fi journal must stay in the free RTC words");

uint32_t platformWifiLogRead(unsigned i) {
  uint32_t v = 0;
  if (i >= wifilog::kWords || !ESP.rtcUserMemoryRead(WIFI_LOG_WORD + i, &v, sizeof(v))) return 0;
  return v;
}

void platformWifiLogWrite(unsigned i, uint32_t v) {
  if (i < wifilog::kWords) ESP.rtcUserMemoryWrite(WIFI_LOG_WORD + i, &v, sizeof(v));
}

uint8_t platformResetCode() {
  const rst_info* info = ESP.getResetInfoPtr();
  return info ? uint8_t(info->reason) : 0;
}

// ---- the reason of a restart -------------------------------------------------
// One RTC user word, in front of the quick restart counter.
static const uint32_t RESTART_NOTE_WORD = 39;
static_assert(RESTART_NOTE_WORD >= 32 && RESTART_NOTE_WORD < QUICK_BOOT_WORD,
              "restart note must stay in the free RTC words");

void platformNoteRestart(RestartWhy why) {
  uint32_t note = restartNote(why);
  ESP.rtcUserMemoryWrite(RESTART_NOTE_WORD, &note, sizeof(note));
}

// What the chip says. It reports a slow rise of the power as an external reset.
static RestartWhy chipRestartWhy() {
  const rst_info* info = ESP.getResetInfoPtr();
  switch (info ? info->reason : uint32_t(REASON_SOFT_RESTART)) {
    case REASON_DEFAULT_RST:
    case REASON_EXT_SYS_RST:   return RestartWhy::Power;
    case REASON_EXCEPTION_RST: return RestartWhy::Crash;
    case REASON_WDT_RST:
    case REASON_SOFT_WDT_RST:  return RestartWhy::Frozen;
    default:                   return RestartWhy::Restart;
  }
}

RestartWhy platformRestartWhy(bool crashed) {
  uint32_t note = 0, none = 0;
  ESP.rtcUserMemoryRead(RESTART_NOTE_WORD, &note, sizeof(note));
  ESP.rtcUserMemoryWrite(RESTART_NOTE_WORD, &none, sizeof(none));
  return restartWhy(chipRestartWhy(), crashed, note);
}

// ---- crash record in RTC user memory ---------------------------------------
// The RTC block has 128 user words (512 B). The core's OTA hand-off to eboot
// (struct eboot_command at 0x60001200) takes the first 32 of them (128 bytes,
// see the note in the core's Esp.cpp): anything written there between
// Update.end() and the reboot corrupts the command and eboot boots the old
// image. The record sits at CRASH_RTC_WORD (CrashRecord.h has the map of the
// words). It is 25 words.
//
// Written only on an abnormal reset: custom_crash_callback() covers exceptions,
// the software watchdog, abort()/out of memory and stack smashes, and is the
// only place the uptime is still known; the hardware watchdog never reaches it,
// so platformCrashRecordBegin() fills the record from rst_info at the next boot,
// with the uptime marked unknown.
// A normal restart leaves the record alone (CrashRecord.h has the decisions).
static_assert(sizeof(PlatformCrashRecord::trace) / 4 == CRASH_TRACE_WORDS, "trace size out of step");
static_assert(CRASH_RST_WDT == REASON_WDT_RST && CRASH_RST_EXCEPTION == REASON_EXCEPTION_RST &&
              CRASH_RST_SOFT_WDT == REASON_SOFT_WDT_RST, "CrashReasonCode out of step with the SDK");
// The RTC user memory is 512 bytes, 128 words (core Esp.cpp: rtcUserMemoryRead
// and Write refuse `offset * 4 + size > 512`); words 0..31 are the OTA hand-off.
static_assert(sizeof(CrashRtc) % 4 == 0 && CRASH_RTC_WORD >= 32 && sizeof(CrashRtc) / 4 + CRASH_RTC_WORD <= 128,
              "crash record must fit the RTC user words, clear of the OTA hand-off");

// The core's own record of its last failed allocation (heap.cpp: set on every
// failed malloc, and by operator new right before it aborts with reason 254).
// Plain extern: core 3.1.2 defines both unconditionally.
extern "C" {
extern void* umm_last_fail_alloc_addr;
extern int umm_last_fail_alloc_size;
}

// Lowest free heap and largest block since boot or the last crash clear, from a
// 100 ms timer: the callback writes them into the record, so a crash says how
// low the heap had been, not only what it was at the last moment. The free
// heap is read every tick (a counter read). The largest block needs a heap
// walk with interrupts off, so it is read once a second (CRASH_BLOCK_EVERY).
static CrashLowWater s_lows;
static os_timer_t s_lowsTimer;
static void lowsTick(void*) {
  if (s_lows.blockDue()) s_lows.sample(ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
  else s_lows.sampleHeap(ESP.getFreeHeap());
}
void platformCrashLowsReset() { s_lows.reset(); }
void platformLows(uint32_t& heap, uint32_t& blk) {
  heap = s_lows.heap() == 0xFFFF ? UINT32_MAX : s_lows.heap();
  blk = s_lows.block() == 0xFFFF ? UINT32_MAX : s_lows.block();
}

static bool crashLoad(CrashRtc& r) {
  if (!ESP.rtcUserMemoryRead(CRASH_RTC_WORD, reinterpret_cast<uint32_t*>(&r), sizeof(r))) return false;
  return r.magic == CRASH_MAGIC && r.check == crashCheck(r);
}

static void crashStore(CrashRtc& r) {
  r.magic = CRASH_MAGIC;
  r.check = crashCheck(r);
  ESP.rtcUserMemoryWrite(CRASH_RTC_WORD, reinterpret_cast<uint32_t*>(&r), sizeof(r));
}

// The core calls this from its exception, software-watchdog, abort and stack-smash handlers, with
// the heap and the flash cache in whatever state the fault left them. So no
// allocation and no Arduino String in here: static buffers and plain stores.
//
// Two writes. The heap walk (getMaxFreeBlockSize runs umm_info with interrupts
// off) can hang or fault on a corrupted heap, and that is a crash we most want
// the record of. So everything that needs no walk is written first, with the
// block "unknown"; then the walk; then the block and a new checksum. If the
// walk never returns, the first write stands, and /api/status shows the record
// without a maxBlock key. getFreeHeap() is safe before the first write: it
// reads a counter and does not walk the heap.
// An older record that was never cleared is not lost silently: it is counted
// in `more` (the newest crash is the one shown).
// `stack` is where the core says the trace starts. After a crash on the
// BearSSL stack the core prints that stack on the serial port, then passes the
// main stack's pointer (core_esp8266_postmortem.cpp), so the trace has no
// BearSSL frames.
extern "C" void custom_crash_callback(struct rst_info* ri, uint32_t stack, uint32_t stackEnd) {
  CrashRtc r;
  const bool have = crashLoad(r);
  const uint32_t more = crashMoreAfter(have, r.more);
  memset(&r, 0, sizeof(r));
  crashCollectTrace(reinterpret_cast<const uint32_t*>(stack), stackEnd > stack ? (stackEnd - stack) / 4 : 0, r.trace);
  crashFillHead(r, ri->reason, ri->exccause, ri->epc1, ri->excvaddr, millis() / 1000, ESP.getFreeHeap(),
                uint32_t(umm_last_fail_alloc_size), uint32_t(umm_last_fail_alloc_addr),
                s_lows.any() ? s_lows.heap() : 0, s_lows.any() ? s_lows.block() : 0, more);
  strlcpy(r.fw, FW_VERSION, sizeof(r.fw));
  crashStore(r);
  crashSealBlock(r, ESP.getMaxFreeBlockSize());
  ESP.rtcUserMemoryWrite(CRASH_RTC_WORD, reinterpret_cast<uint32_t*>(&r), sizeof(r));
}

bool platformCrashRecordBegin() {
  s_lows.reset();
  os_timer_setfn(&s_lowsTimer, lowsTick, nullptr);
  os_timer_arm(&s_lowsTimer, 100, true);
  struct rst_info* ri = ESP.getResetInfoPtr();
  if (!ri) return false;
  CrashRtc r;
  bool have = crashLoad(r);
  switch (crashBootAction(have, have && (r.flags & CRASH_PENDING), ri->reason)) {
    case CRASH_KEEP:
      break;
    case CRASH_ADOPT:   // custom_crash_callback() wrote this one
      r.flags = crashAdoptFlags(r.flags);
      crashStore(r);
      return true;
    case CRASH_CAPTURE:
      // Hardware watchdog, or a crash the callback didn't see: the ROM still
      // left the registers in rst_info, only the uptime is gone.
      {
        const uint32_t more = crashMoreAfter(have, r.more);
        memset(&r, 0, sizeof(r));
        r.more = more;
      }
      r.exccause  = ri->exccause;
      r.epc1      = ri->epc1;
      r.excvaddr  = ri->excvaddr;
      r.rstReason = ri->reason;
      strlcpy(r.fw, FW_VERSION, sizeof(r.fw));   // the booted image, not necessarily the crashed one
      crashStore(r);
      return true;
  }
  return false;
}

bool platformCrashRecordGet(PlatformCrashRecord& out) {
  CrashRtc r;
  if (!crashLoad(r)) return false;
  crashToSnapshot(r, out);
  return true;
}

void platformCrashRecordClear() {
  uint32_t zero[sizeof(CrashRtc) / 4] = {0};
  ESP.rtcUserMemoryWrite(CRASH_RTC_WORD, zero, sizeof(zero));
}

#endif  // ARDUINO_ARCH_ESP8266
