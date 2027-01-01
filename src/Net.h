// Net.h — WiFi station / fallback AP / captive portal / mDNS
#pragma once
#include <Arduino.h>
#include "Settings.h"
#include "config.h"   // USP_WIFI_LOG
#include "MiniEventLog.h"   // USP_MINI_HISTORY
#include "WifiDrops.h"
#include "MiniDiag.h"   // USP_MINI_DIAG_REPORTS

enum NetMode { NET_STA, NET_AP };

// Connects to the configured station; falls back to AP if that fails or no
// credentials are stored. In AP mode with saved networks, netLoop retries them
// in the background and reboots once one joins. `onProgress` (optional) is called with short status
// strings so the display can show what's happening during the boot connect.
void netBegin(const Settings& s, void (*onProgress)(const char*) = nullptr);
void netLoop();           // pump DNS (AP) / mDNS (STA) / reconnect

#if defined(ARDUINO_ARCH_ESP8266)
// Drop the connection and join the same network again, for the alert checks.
// NotNow: nothing was done. There is no connection, or the last join was less
// than 5 minutes ago (DeadLinkRecovery.h).
enum class Rejoin : uint8_t { NotNow, Refused, Accepted };
Rejoin netRejoin();
#endif
#if defined(ARDUINO_ARCH_ESP32)
// Losses of the network since the start (WifiDrops.h), for /api/status: a
// copy, because the Wi-Fi events may add to them at any time.
uspmini::WifiDrops netDrops();
#endif
#if USP_MINI_HISTORY
// The last loss that is over and the one that goes on, for the event history.
uspmini::WifiLosses netWifiLosses();
#endif
#if USP_MINI_DIAG_REPORTS
uint32_t netLongestLossMs();   // the longest loss since the start, for the reports
#endif

NetMode  netMode();
bool     netConnected();  // STA associated with an IP
String   netIP();         // current IP (STA or AP)
uint32_t netIPv4();       // network-order IPv4, zero if STA disconnected
const char* netHostname(); // effective DHCP and mDNS name; stable until reboot
String   netSSID();       // joined SSID (STA) or AP SSID
int      netRSSI();       // STA signal, 0 in AP mode

// Setup-mode retry on/off (on by default). Off in safe mode: a join there
// reboots, and a software restart would clear the crash flag that holds the
// device in safe mode.
void        netAllowRetry(bool on);

// Last failed join, e.g. "Home: wrong password? (15)"; empty once joined.
bool netApAvailable();
int  netApClients();      // devices joined to the setup hotspot now
const char* netFailReason();
uint16_t    netFailSeq();     // changes whenever netFailReason() does

// Wi-Fi event journal (WifiLog.h): kept across restarts, shown in
// /api/status as "wifiLog". netLogRestart() records a planned restart
// (wifilog::RestartCause) right before ESP.restart(). netLogText() writes
// event `i` (0 = oldest, up to netLogCount() - 1) as a short text line.
// Without the journal (USP_WIFI_LOG 0, config.h) they do nothing.
#if USP_WIFI_LOG
void     netLogRestart(uint8_t cause);
unsigned netLogCount();
void     netLogText(unsigned i, char* buf, unsigned size);
#else
inline void     netLogRestart(uint8_t) {}
inline unsigned netLogCount() { return 0; }
inline void     netLogText(unsigned, char* buf, unsigned size) { if (size) buf[0] = 0; }
#endif
