// Platform_esp32.cpp — the chip helpers of Platform.h for the ESP32-C2
// (SDC2 board): time sync, reset reason, the quick restart counter, the
// crash record and the "firmware works" confirmation for the boot loader.
// The ESP8266 versions are in Platform.cpp.
//
// Memory that survives a restart: the ESP32-C2 has no RTC user memory like
// the ESP8266. Variables marked __NOINIT_ATTR are left alone by the start-up
// code, so they keep their value over a software restart, a crash and a
// watchdog reset. After a power cut they hold random data, so each one
// carries a magic number and a check.
#if defined(ARDUINO_ARCH_ESP32)
#include "Platform.h"
#include "config.h"
#include "ClosedConnectionsLwip.h"
#include "CrashRecord.h"
#include "LiveHeapLows.h"
#include "WifiLog.h"
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>

#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_netif.h>   // esp_netif_tcpip_exec(): call the network library safely
#include <esp_ota_ops.h>
#include <esp_sntp.h>
#include <esp_timer.h>

// ---- time sync ----------------------------------------------------------------
// How often the clock asks the time server: every 2 minutes, as on the
// ESP8266 (MiniNtpCadence.cpp says why).
static const uint32_t kSntpIntervalMs = 120000;

void platformTimeBegin(const char* tz, const char* s1, const char* s2) {
  sntp_set_sync_interval(kSntpIntervalMs);
  configTzTime(tz, s1, s2);   // sets the time zone and starts time sync
}

static void (*s_syncCb)() = nullptr;
// Called by the time sync service each time it has set the clock.
static void sntpSyncNotify(struct timeval*) {
  if (s_syncCb) s_syncCb();
}

void platformOnTimeSync(void (*cb)()) {
  s_syncCb = cb;
  sntp_set_time_sync_notification_cb(sntpSyncNotify);
}

// ---- closed connections -----------------------------------------------------
// How often the list of connections is looked at. Each look locks the network
// library, which may have to finish its own work first, so not in every pass.
static const uint32_t kClosedLookMs = 1000;

// Runs while the network library is locked: only then its list stands still.
static esp_err_t dropWhileLocked(void*) {
  closedconn::dropSilent(millis());
  return ESP_OK;
}

void platformDropClosedConnections() {
  // Networking stays off when the settings could not be read. The library may
  // not have been started then, and it must not be called.
  if (!sys_thread_tcpip(LWIP_CORE_IS_TCPIP_INITIALIZED)) return;
  static uint32_t lastLook = 0;
  const uint32_t now = millis();
  if (now - lastLook < kClosedLookMs) return;
  lastLook = now;
  esp_netif_tcpip_exec(dropWhileLocked, nullptr);
}

// ---- reset reason ---------------------------------------------------------------
// A short text for each reset reason, and whether it counts as a crash.
static const char* resetText(esp_reset_reason_t why, bool& crash) {
  crash = false;
  switch (why) {
    case ESP_RST_POWERON:   return "Power on";
    case ESP_RST_EXT:       return "External reset";
    case ESP_RST_SW:        return "Software restart";
    case ESP_RST_BROWNOUT:  return "Brownout";
    case ESP_RST_DEEPSLEEP: return "Deep-sleep wake";
    case ESP_RST_PANIC:     crash = true; return "Exception/panic";
    case ESP_RST_INT_WDT:   crash = true; return "Interrupt watchdog";
    case ESP_RST_TASK_WDT:  crash = true; return "Task watchdog";
    case ESP_RST_WDT:       crash = true; return "Watchdog";
    default:                return "Unknown";
  }
}

PlatformReset platformResetInfo() {
  PlatformReset r;
  r.epc[0] = 0;
  r.addr[0] = 0;
  r.reason = resetText(esp_reset_reason(), r.wasCrash);
  return r;
}

bool platformRestartedAfterFault() {
  bool crash = false;
  resetText(esp_reset_reason(), crash);
  return crash;
}

// The crash record's reason code for this reset, or 0 for a normal one.
static uint8_t crashCode(esp_reset_reason_t why) {
  if (why == ESP_RST_PANIC) return CRASH_RST_PANIC;
  if (why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT) return CRASH_RST_ANY_WDT;
  return 0;
}

// ---- firmware confirmation -------------------------------------------------------
// A firmware installed by an updater whose boot loader can go back starts in
// the "pending verify" state. If it is not confirmed before the next
// restart, the boot loader starts the previous firmware again.
//
// The ESP32 core would confirm at once, before setup(). This tells it not to:
// the panel confirms itself after it has run normally for a while
// (platformConfirmFirmware() from main.cpp), so a new firmware that crashes
// right at start is undone by the boot loader.
extern "C" bool verifyRollbackLater() { return true; }

bool platformConfirmFirmware() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  // No state stored (a firmware written over the cable, or a boot loader
  // without the "go back" feature): there is nothing to confirm.
  if (!running || esp_ota_get_state_partition(running, &state) != ESP_OK) return true;
  if (state != ESP_OTA_IMG_PENDING_VERIFY) return true;
  if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) {
    Serial.println("[boot] firmware confirmation failed, will try again");
    return false;
  }
  Serial.println("[boot] firmware confirmed");
  return true;
}

// ---- quick restart counter -------------------------------------------------------
static const uint32_t QUICK_BOOT_MAGIC = 0x51424331;   // "QBC1"
static __NOINIT_ATTR uint32_t s_quickBoot[2];           // magic, count

uint8_t platformQuickBootCount() {
  const bool counts = esp_reset_reason() == ESP_RST_SW || crashCode(esp_reset_reason()) != 0;
  const bool valid = s_quickBoot[0] == QUICK_BOOT_MAGIC && s_quickBoot[1] < 255;
  const uint32_t count = !counts ? 0 : valid ? s_quickBoot[1] + 1 : 1;
  s_quickBoot[0] = QUICK_BOOT_MAGIC;
  s_quickBoot[1] = count;
  return uint8_t(count);
}

void platformQuickBootClear() {
  s_quickBoot[0] = QUICK_BOOT_MAGIC;
  s_quickBoot[1] = 0;
}

// ---- Wi-Fi event journal ----------------------------------------------------
// Not kept on the ESP32 (config.h refuses USP_WIFI_LOG=1 here): its Wi-Fi
// events run in their own task, at the same time as the loop, and the
// journal has no lock. Reading gives 0, so the journal counts as empty.
uint32_t platformWifiLogRead(unsigned) { return 0; }
void platformWifiLogWrite(unsigned, uint32_t) {}

uint8_t platformResetCode() { return uint8_t(esp_reset_reason()); }

// ---- the reason of a restart -------------------------------------------------------
static __NOINIT_ATTR uint32_t s_restartNote;

void platformNoteRestart(RestartWhy why) { s_restartNote = restartNote(why); }

// What the chip says.
static RestartWhy chipRestartWhy() {
  const esp_reset_reason_t why = esp_reset_reason();
  if (why == ESP_RST_POWERON || why == ESP_RST_EXT) return RestartWhy::Power;
  if (why == ESP_RST_BROWNOUT) return RestartWhy::LowPower;
  const uint8_t code = crashCode(why);
  if (!code) return RestartWhy::Restart;
  return code == CRASH_RST_PANIC ? RestartWhy::Crash : RestartWhy::Frozen;
}

RestartWhy platformRestartWhy(bool crashed) {
  const uint32_t note = s_restartNote;
  s_restartNote = 0;
  return restartWhy(chipRestartWhy(), crashed, note);
}

// ---- crash record ------------------------------------------------------------------
// The same record as on the ESP8266 (CrashRecord.h), kept in memory that
// survives a restart. The ESP32 has no crash callback here, so the record
// is written at the next start from the reset reason only: no registers,
// no uptime and no heap figures (the status shows the live heap lows).
static __NOINIT_ATTR CrashRtc s_record;
static uspmini::LiveHeapLows s_lows;
static portMUX_TYPE s_lowsMux = portMUX_INITIALIZER_UNLOCKED;
static esp_timer_handle_t s_lowsTimer = nullptr;

// Free heap and largest free block of the internal RAM.
static uint32_t freeHeapNow() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
static uint32_t blockNow() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

// Every 100 ms: the free heap, and once a second the largest block.
static void lowsTick(void*) {
  portENTER_CRITICAL(&s_lowsMux);
  const bool measureBlock = s_lows.blockDue();
  const uint32_t generation = s_lows.generation();
  portEXIT_CRITICAL(&s_lowsMux);
  // Never call heap_caps APIs while holding this lock.
  const uint32_t heap = freeHeapNow();
  const uint32_t block = measureBlock ? blockNow() : 0;
  portENTER_CRITICAL(&s_lowsMux);
  if (generation == s_lows.generation())
    s_lows.sample(heap, block, measureBlock);
  portEXIT_CRITICAL(&s_lowsMux);
}

void platformCrashLowsReset() {
  portENTER_CRITICAL(&s_lowsMux);
  s_lows.reset();
  portEXIT_CRITICAL(&s_lowsMux);
}

void platformLows(uint32_t& heap, uint32_t& blk) {
  portENTER_CRITICAL(&s_lowsMux);
  heap = s_lows.heap();
  blk = s_lows.block();
  portEXIT_CRITICAL(&s_lowsMux);
}

static bool crashLoad(CrashRtc& r) {
  r = s_record;
  return r.magic == CRASH_MAGIC && r.check == crashCheck(r);
}

static void crashStore(CrashRtc& r) {
  r.magic = CRASH_MAGIC;
  r.check = crashCheck(r);
  s_record = r;
}

// Write the record of the crash that caused this start.
static void crashCapture(uint8_t code) {
  CrashRtc r;
  const bool have = crashLoad(r);
  const uint32_t more = crashMoreAfter(have, r.more);
  memset(&r, 0, sizeof(r));
  r.more = more;
  r.rstReason = code;
  strlcpy(r.fw, FW_VERSION, sizeof(r.fw));   // the started image, maybe not the crashed one
  crashStore(r);
}

// Start the 100 ms sampler of the heap lows.
static void startLowsTimer() {
  const esp_timer_create_args_t args = {lowsTick, nullptr, ESP_TIMER_TASK, "lows", false};
  if (!s_lowsTimer && esp_timer_create(&args, &s_lowsTimer) != ESP_OK) return;
  esp_timer_start_periodic(s_lowsTimer, 100000);   // microseconds
}

bool platformCrashRecordBegin() {
  const esp_reset_reason_t why = esp_reset_reason();
  const uint8_t code = crashCode(why);
  // After a power cut the surviving memory holds random data: start clean.
  if (why == ESP_RST_POWERON || why == ESP_RST_BROWNOUT) memset(&s_record, 0, sizeof(s_record));
  if (code) crashCapture(code);
  platformCrashLowsReset();
  startLowsTimer();
  return code != 0;
}

bool platformCrashRecordGet(PlatformCrashRecord& out) {
  CrashRtc r;
  if (!crashLoad(r)) return false;
  crashToSnapshot(r, out);
  return true;
}

void platformCrashRecordClear() { memset(&s_record, 0, sizeof(s_record)); }

#endif  // ARDUINO_ARCH_ESP32
