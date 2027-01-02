// Platform.h — chip SDK headers and small helpers around the chip:
// reset reason, heap figures, time sync and the crash record.
//
// Two chips: the ESP8266 (GeekMagic SmallTV Ultra) and the ESP32-C2 (SDC2
// board, built with -D USP_BOARD_SDC2). The rest of the firmware calls the
// helpers below and does not need to know which chip it runs on.
#pragma once
#include "CrashRecord.h"
#include "RestartWhy.h"
#include <Arduino.h>
#include <time.h>

#if defined(ARDUINO_ARCH_ESP32)
// ================================ ESP32-C2 =================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_random.h>
#include <esp_mac.h>

using WebServerClass = WebServer;
// On the ESP32 the plain and the TLS client are both NetworkClient.
using NetClient      = NetworkClient;

static inline bool platformSetHostname(const char* h) { return WiFi.setHostname(h); }
static inline bool platformReadStationMac(uint8_t* mac) { return esp_read_mac(mac, ESP_MAC_WIFI_STA)==ESP_OK; }
// Sets the time zone and starts time sync; the sync interval is set in
// Platform_esp32.cpp (the ESP8266 asks MiniNtpCadence.cpp for it).
void platformTimeBegin(const char* tz, const char* s1, const char* s2);
// The name of the panel in the home network (mDNS). The ESP32 answers from a
// task of its own: nothing to do in the loop.
static inline void platformMdnsBegin(const char* name) {
  if (MDNS.begin(name)) MDNS.addService("http", "tcp", 80);
}
static inline void platformMdnsUpdate() {}
// Free the connections that the panel has closed and whose other side no
// longer answers (ClosedConnections.h). Call in every pass of the main loop.
void platformDropClosedConnections();
static inline bool platformScanIsOpen(int i) { return WiFi.encryptionType(i) == WIFI_AUTH_OPEN; }
static inline String platformUpdateError() { return String(Update.errorString()); }
static inline uint32_t platformChipId() { return uint32_t(ESP.getEfuseMac()); }
// A random number from the hardware generator (real random while the radio is on).
static inline uint32_t platformRandom() { return esp_random(); }

// Radio settings before every Wi-Fi join: keep the radio awake (see Net.cpp).
static inline void platformWifiRadioDefaults() { WiFi.setSleep(false); }

// Why the chip started. The ESP32 gives no fault address, so epc and addr
// stay empty; a crash or a watchdog still counts as a crash.
struct PlatformReset { String reason; bool wasCrash; char epc[16]; char addr[16]; };
PlatformReset platformResetInfo();
// True when the last restart came from a watchdog or a crash.
bool platformRestartedAfterFault();

// The ESP32 keeps no TLS session between requests: an empty stand-in.
struct TlsSession {};

// Heap figures for the TLS and update checks (largest block in one piece).
static inline uint32_t platformFreeHeap() { return ESP.getFreeHeap(); }
// Seconds since the start. millis() starts again from 0 after 49.7 days;
// this clock does not, so a smaller uptime always means a restart.
static inline uint32_t platformUptimeSec() { return uint32_t(esp_timer_get_time() / 1000000); }
static inline uint32_t platformMaxFreeBlock() { return ESP.getMaxAllocHeap(); }
// ESP8266 only (a separate main stack): 0 here, and the status leaves it out.
static inline uint32_t platformFreeContStack() { return 0; }

// Tell the boot loader that this firmware works. The boot loader that the
// CAW Clock installer leaves on the SDC2 board can go back to the previous
// firmware when a new one never says so. Call once the panel has run
// normally for a while (main.cpp). Gives true when the firmware is now
// confirmed or had nothing to confirm, false when the confirmation failed
// (the caller tries again later).
bool platformConfirmFirmware();

#else
// ================================= ESP8266 =================================
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <WiFiUdp.h>
extern "C" {
#include <user_interface.h>   // struct rst_info + REASON_* (reset cause / crash PC)
}

using WebServerClass = ESP8266WebServer;
// On the ESP8266, BearSSL::WiFiClientSecure derives from WiFiClient, so WiFiClient
// is the base that can hold either a plain or a TLS client.
using NetClient      = WiFiClient;

static inline bool platformSetHostname(const char* h) { return WiFi.hostname(h); }
static inline bool platformReadStationMac(uint8_t* mac) { return wifi_get_macaddr(STATION_IF,mac); }
static inline void platformTimeBegin(const char* tz, const char* s1, const char* s2) {
  configTime(tz, s1, s2);     // ESP8266 core: TZ-string overload, sets TZ + starts SNTP
}
// The name of the panel in the home network (MiniMdns.h). `name` must stay in
// memory. Call the second one in every pass of the main loop.
void platformMdnsBegin(const char* name);
void platformMdnsUpdate();
// Free the connections that the panel has closed and whose other side no
// longer answers (ClosedConnections.h). Call in every pass of the main loop.
void platformDropClosedConnections();
static inline bool platformScanIsOpen(int i) { return WiFi.encryptionType(i) == ENC_TYPE_NONE; }
static inline String platformUpdateError() { return Update.getErrorString(); }
static inline uint32_t platformChipId() { return ESP.getChipId(); }
static inline uint32_t platformRandom() { return ESP.random(); }

// Put the PHY mode and TX power back to the SDK defaults and keep the radio
// awake before every join (Net.cpp, beginJoin() says why).
static inline void platformWifiRadioDefaults() {
  WiFi.setPhyMode(WIFI_PHY_MODE_11N);
  WiFi.setOutputPower(20.5f);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
}

// Reset / crash info from the ESP8266 boot ROM (Xtensa exception PC + fault addr).
struct PlatformReset { String reason; bool wasCrash; char epc[16]; char addr[16]; };
static inline PlatformReset platformResetInfo() {
  PlatformReset r; r.wasCrash = false; r.epc[0] = 0; r.addr[0] = 0;
  r.reason = ESP.getResetReason();
  struct rst_info* ri = ESP.getResetInfoPtr();
  if (ri && ri->reason == REASON_EXCEPTION_RST) {
    r.wasCrash = true;
    snprintf(r.epc,  sizeof(r.epc),  "0x%08x", (unsigned)ri->epc1);
    snprintf(r.addr, sizeof(r.addr), "0x%08x", (unsigned)ri->excvaddr);
  }
  return r;
}

// True when the last restart came from a watchdog or a crash.
static inline bool platformRestartedAfterFault() {
  const rst_info* info = ESP.getResetInfoPtr();
  return info && (info->reason == REASON_WDT_RST || info->reason == REASON_EXCEPTION_RST ||
                  info->reason == REASON_SOFT_WDT_RST);
}

using TlsSession = BearSSL::Session;

// Diagnostics for the TLS memory squeeze (largest contiguous heap block the
// handshake must find, and the separate primary "cont" stack headroom).
static inline uint32_t platformFreeHeap() { return ESP.getFreeHeap(); }
// Seconds since the start. millis() starts again from 0 after 49.7 days;
// this clock does not, so a smaller uptime always means a restart.
static inline uint32_t platformUptimeSec() { return uint32_t(micros64() / 1000000); }
static inline uint32_t platformMaxFreeBlock() { return ESP.getMaxFreeBlockSize(); }
static inline uint32_t platformFreeContStack() { return ESP.getFreeContStack(); }
// The ESP8266 boot loader has no "confirm" step: nothing to confirm.
static inline bool platformConfirmFirmware() { return true; }

#endif

// ---- common: wall-clock time (SNTP) ---------------------------------------
// True once SNTP has set the clock (epoch past 2021-01-01). Until then the
// caller must treat time as unknown (night mode stays off = fail-safe on).
static inline bool platformTimeValid() { return time(nullptr) > 1609459200; }

// Register a callback fired on every successful SNTP sync (the "NTP was just
// reachable and set the clock" signal used to trust the clock for night mode).
// Defined per core in Platform.cpp. Call once, after platformTimeBegin.
void platformOnTimeSync(void (*cb)());

// ---- common: record of the last crash --------------------------------------
// What the previous abnormal reset (exception, watchdog, abort() or stack
// overflow) left behind. On the ESP8266 it lives in RTC user memory, so it
// survives a normal restart, and also a power-on reset as long as the RTC
// contents are still valid (a brief dip in power). It is kept until
// platformCrashRecordClear() or until power is really lost; no flash is
// written.
// The fields are described at CrashSnapshot (CrashRecord.h).
typedef CrashSnapshot PlatformCrashRecord;
// Call once at boot, before anything can reset the chip again. On the ESP8266
// it also starts the 100 ms sampler of the heap lows. Gives true when the
// last run ended with a crash or a watchdog.
bool platformCrashRecordBegin();
// Start the lows over: at boot and on POST /api/crash/clear, never on a status
// read.
void platformCrashLowsReset();
// Live sampled minima since boot or the last clear. UINT32_MAX means no
// sample yet. ESP8266 RTC crash storage retains its separate compact ABI.
void platformLows(uint32_t& heap, uint32_t& blk);
bool platformCrashRecordGet(PlatformCrashRecord& out);
void platformCrashRecordClear();

// ---- quick restart counter (RTC memory, survives a restart) ---------------
// platformQuickBootCount() adds this boot and returns how many boots in a row
// ended before platformQuickBootClear() was called (the panel calls it after
// it has run for a while). Only restarts by the panel itself count: a crash,
// a watchdog or a software restart. Switching the power on (also after a
// short power dip) starts again from 0, so flickering mains cannot trigger
// the rescue mode.
uint8_t platformQuickBootCount();
void platformQuickBootClear();

// ---- Wi-Fi event journal (RTC memory, survives a restart) -----------------
// Word `i` (0 .. wifilog::kWords - 1) of the journal kept by Net.cpp
// (WifiLog.h). On the ESP8266 these are RTC user words clear of the OTA
// hand-off, the quick restart counter and the crash record; on the ESP32 a
// block of memory the start-up code leaves alone. Lost when power is lost.
uint32_t platformWifiLogRead(unsigned i);
void platformWifiLogWrite(unsigned i, uint32_t v);
// The chip's own number for why it started (ESP8266 rst_info.reason,
// ESP32 esp_reset_reason()), for the journal.
uint8_t platformResetCode();

// ---- the reason of a restart (RestartWhy.h) -------------------------------
// Call platformNoteRestart() right before ESP.restart(), so the next start
// can say why. platformRestartWhy() tells why this start happened and
// deletes the note: call it once, with the answer of
// platformCrashRecordBegin().
void platformNoteRestart(RestartWhy why);
RestartWhy platformRestartWhy(bool crashed);

// ---- small files on the flash chip ----------------------------------------
// The longest time one write may take: the flash chip needs up to 0.4 s to
// erase a block, and a write can need two. A write starts only when it
// surely ends before the next alert check (MiniClient::lanStepFits()).
constexpr uint32_t kFileWriteWorstMs = 1000;
// Opening a file needs a little memory; alert checks need it more. Ask this
// last, only when a file is about to be opened: finding the largest free
// piece takes the ESP8266 a walk through its whole memory.
inline bool fileMemoryFits() { return platformMaxFreeBlock() >= 4096; }
