// config.h — compile-time constants of Ukraine Status Panel Mini.
//
// Hardware: GeekMagic SmallTV Ultra, ESP-12F (ESP8266, 4 MiB flash) with a
// 1.54" 240x240 ST7789 IPS screen; pin map in board_esp8266.h.
// Or, built with -D USP_BOARD_SDC2: the JUZIPi SD PRO "SDC2" board, ESP8684H
// (ESP32-C2) with the same screen on other pins; pin map in board_sdc2.h.
#pragma once

// ---------------------------------------------------------------------------
// Firmware identity (shown in the web UI and in /api/status)
// ---------------------------------------------------------------------------
#define FW_NAME     "USP Mini"
#define FW_VERSION  "0.7.0"
#ifndef FW_VERSION_SUFFIX
#define FW_VERSION_SUFFIX "-dev1"
#endif
// 1: planned power outage schedule (Power screen). 0: a build with alerts
// but without the schedule or SvitloBot: no schedule/report/ping requests,
// no Power or SvitloBot screen, and the web page hides both settings.
#ifndef USP_MINI_POWER
#define USP_MINI_POWER 1
#endif
// 1: optional MQTT / Home Assistant report (MiniMqtt.h, off until the owner
// turns it on). 0: a build without it: no MQTT code, no "mqtt" settings,
// and the web page hides the MQTT tab.
// Every published build has it.
#ifndef USP_MINI_MQTT
#define USP_MINI_MQTT 1
#endif
// Shown in the status, so a panel tells which image it runs. The update
// check looks for exactly this name in latest.json, so a panel is never
// offered a file built for the other board.
#include "BoardTarget.h"
#if defined(USP_CUSTOM_BUILD)
// A set of features somebody chose (tools/build_custom.py). No update list
// has this name, so such a panel is never offered a usual file by itself.
#define FW_VARIANT FW_BOARD "-custom"
#elif defined(USP_ENABLE_EXPERIMENTAL_TOUCH)
#if USP_ENABLE_EXPERIMENTAL_TOUCH != 1 || !defined(USP_TOUCH_PIN)
#error "Experimental touch requires a supported board and explicit value 1"
#endif
#if !defined(USP_MINI_SHELLY) || USP_MINI_SHELLY != 0
#error "Experimental touch is only qualified without Shelly"
#endif
// Only NM-TV gets a touch build without the outage schedule: with touch
// and the schedule, its 1.5 MB program slot keeps less than 8 KB free.
// The variant name says so, so this image never passes for a Main one.
#if USP_MINI_POWER == 0 && !defined(USP_BOARD_NMTV)
#error "Experimental touch without the outage schedule is NM-TV only"
#endif
#if USP_MINI_POWER == 0
#define FW_VARIANT FW_BOARD "-nopower-touch"
#else
#define FW_VARIANT FW_BOARD "-noshelly-touch"
#endif
#elif USP_MINI_POWER == 0
#define FW_VARIANT  FW_BOARD "-nopower"
#elif defined(USP_MINI_SHELLY) && USP_MINI_SHELLY == 0
#define FW_VARIANT  FW_BOARD "-noshelly"
#else
#define FW_VARIANT  FW_BOARD
#endif
#define REPO_URL    "https://github.com/iSentinel/ukraine-status-panel-mini"

// ---------------------------------------------------------------------------
// Display wiring (TFT_* pins, TFT_BGR, HAS_LDR/LDR_PIN/ADC_MAX)
// ---------------------------------------------------------------------------
// Board wiring selected by BoardTarget.h.

#define TFT_WIDTH  240
#define TFT_HEIGHT 240
// 1 on the board with the square 480 x 480 glass (MiniGlass.h).
#ifndef USP_SQUARE_SCREEN
#define USP_SQUARE_SCREEN 0
#endif
// 1 on the board with the long 640 x 172 glass (MiniStrip.h).
#ifndef USP_STRIP_SCREEN
#define USP_STRIP_SCREEN 0
#endif
// On these boards the 240 x 240 screens are drawn into a picture in memory
// (PanelSmall.h) and then put on the glass in another size.
#define USP_SMALL_PICTURE (USP_SQUARE_SCREEN || USP_STRIP_SCREEN)
// Points of a larger glass on each side of the 240 x 240 screens.
#ifndef TFT_MARGIN
#define TFT_MARGIN 0
#endif
// The whole glass, as the owner sees it. A glass that is not a square sets
// its own size in the board header.
#ifndef GLASS_WIDTH
#define GLASS_WIDTH (TFT_WIDTH + 2 * TFT_MARGIN)
#define GLASS_HEIGHT (TFT_HEIGHT + 2 * TFT_MARGIN)
#endif

// Panel RAM offsets per rotation pair (Arduino_GFX: offset1 -> rotation 0/1,
// offset2 -> rotation 2/3). The ST7789 is a 240x320 controller but the 1.54"
// glass only uses RAM rows 0-239. When the picture is turned by 180 degrees
// the controller scans from the other end, so the row offset must be 80 or
// the image slides 80 px off the glass.
// A board with another glass sets its own offsets in its header.
#ifndef TFT_COL_OFFSET1
#define TFT_COL_OFFSET1 0
#define TFT_ROW_OFFSET1 0
#define TFT_COL_OFFSET2 0
#define TFT_ROW_OFFSET2 80
#endif

// ---------------------------------------------------------------------------
// Limits
// ---------------------------------------------------------------------------
#define MAX_WIFI_NETS 4   // saved Wi-Fi networks; the strongest visible one wins

// Wi-Fi event journal (WifiLog.h, docs/WIFI_LOG.md). On by default on the
// ESP8266 (SmallTV Ultra, where issue 42 happens). Off by default on the
// ESP32 boards, and cannot be turned on there: the NM-TV image has no flash
// left for it, and the ESP32 runs Wi-Fi events in their own task, at the
// same time as the loop, while the journal has no lock.
#ifndef USP_WIFI_LOG
#if defined(ARDUINO_ARCH_ESP8266)
#define USP_WIFI_LOG 1
#else
#define USP_WIFI_LOG 0
#endif
#endif
#if USP_WIFI_LOG && !defined(ARDUINO_ARCH_ESP8266)
#error "USP_WIFI_LOG works only on the ESP8266 (see the note above)"
#endif

// ---------------------------------------------------------------------------
// Web UI password (off by default). Digest auth, so the password itself is
// never sent over the network even though the page is plain HTTP.
// AUTH_REALM stays "SmallTV": browsers keep saved passwords per realm.
// ---------------------------------------------------------------------------
#define MAX_AUTH_USER_LEN 32
#define MAX_AUTH_PASS_LEN 64
#define DEFAULT_AUTH_USER "admin"
#define AUTH_REALM        "SmallTV"

// ---------------------------------------------------------------------------
// Display mode. The panel has one mode; the number is kept in the settings
// for compatibility with older settings files.
// ---------------------------------------------------------------------------
#define MODE_MINI    8
#define DEFAULT_MODE MODE_MINI

// ---------------------------------------------------------------------------
// Defaults (used on first boot and after a factory reset)
// ---------------------------------------------------------------------------
#define DEFAULT_AP_SSID    "USP-mini-Setup"
#define DEFAULT_AP_PASS    ""     // empty => open setup hotspot
#define DEFAULT_HOSTNAME   "usp-mini"   // automatic Wi-Fi MAC hostname sentinel
#define DEFAULT_BRIGHTNESS 50     // 0..100 %; used until a value is saved in the settings

// --- Panel colour correction ---
// Panels differ in white balance, and some have red and blue swapped. AUTO
// keeps the board header's TFT_BGR default; RGB/BGR force the colour order.
#define COLOR_ORDER_AUTO     0
#define COLOR_ORDER_RGB      1
#define COLOR_ORDER_BGR      2
#define DEFAULT_COLOR_ORDER  COLOR_ORDER_AUTO
#define DEFAULT_COLOR_INVERT false
#define DEFAULT_COLOR_GAIN   100  // percent per channel; 50..150 accepted
#define MIN_COLOR_GAIN       50
#define MAX_COLOR_GAIN       150

// --- Clock and night mode ---
#define NTP_SERVER1             "pool.ntp.org"
#define NTP_SERVER2             "time.nist.gov"
#define DEFAULT_TZ_NAME         "Europe/Kyiv"
#define DEFAULT_TZ_POSIX        "EET-2EEST,M3.5.0/3,M10.5.0/4"
#define DEFAULT_NIGHT_ENABLED   false
#define DEFAULT_NIGHT_START_MIN 1320  // 22:00
#define DEFAULT_NIGHT_END_MIN   420   // 07:00
#define DEFAULT_NIGHT_LEVEL     0     // 0..100, 0 = backlight fully off

// Night mode only starts when the clock was confirmed by a time sync within
// NIGHT_NTP_TRUST_MS (otherwise the clock may be wrong and the screen stays
// on). While waiting for such a sync, a new one is requested every
// NIGHT_NTP_RESYNC_MS. Once night mode is on, it stays on until morning.
#define NIGHT_NTP_TRUST_MS  300000UL  // 5 min
#define NIGHT_NTP_RESYNC_MS 30000UL
