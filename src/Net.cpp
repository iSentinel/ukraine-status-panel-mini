#include "Net.h"
#include "MiniWifiRetryPolicy.h"
#include "MiniApPolicy.h"
#include "MiniHostname.h"
#include "MiniSettingsIntegrity.h"
#include "Platform.h"
#include "BuildInfo.h"
#include "DeadLinkRecovery.h"
#include "KeepAliveGuard.h"
#include "WifiLog.h"
#include "config.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#include "WebPortal.h"      // webPortalUsedAt(): when a person last used the page
#include "TlsGate.h"        // tlsFreeNeed(): the memory the alert check asks for
#include <DNSServer.h>

static NetMode     g_mode = NET_AP;
static DNSServer   g_dns;
static char        g_hostname[uspmini::kHostnameCapacity]="usp-mini";
static String      g_apSsid;
static uint32_t    g_lastReconnect = 0;
static const Settings* g_cfg = nullptr;  // for runtime failover between saved networks
static int8_t      g_curNet = -1;        // settings index of the joined network
static uint32_t    g_downSince = 0;      // 0 = connected; else millis() the drop began
#if defined(ARDUINO_ARCH_ESP8266)
static uspmini::DeadLinkRecovery g_deadLink;
#endif

// Why the last join failed. The driver reports a disconnect reason code from
// its event task; the boot loop and the setup-mode retry turn it into a short
// text for the setup screen and /api/status. Reasons 8 (ASSOC_LEAVE) and 36
// (STA_LEAVING, ESP-IDF 5) are our own WiFi.disconnect() or the one inside
// WiFi.begin(), and would otherwise overwrite the real cause.
static volatile uint16_t g_lastReason = 0;
static volatile bool     g_assoc = false;   // associated, maybe still waiting for DHCP
static String      g_failText;
static uint16_t    g_failSeq = 0;           // bumped on every new failure text

// Setup-mode retry: while the AP is up and nobody is on it, try the saved
// networks again in the background (AP+STA), one at a time. When and which
// one is decided in MiniWifiRetryPolicy.h (SetupRetry).
static uspmini::SetupRetry g_setup;
static bool        g_retryAllowed = true;   // off in safe mode, see netAllowRetry()
// One bit per saved network, for SetupRetry: its join gets the long time
// limit. A retry gets the same limit the boot join gave it: a longer one
// would join here, reboot, fail the shorter boot join again, and cycle like
// that forever.
static uint8_t     g_longJoin = 0;
static_assert(MAX_WIFI_NETS <= 8, "one bit per saved network");

// Wi-Fi event journal (WifiLog.h, issue 42). It lives in memory that
// survives a restart, so after a long loss of the network /api/status still
// shows what happened before the panel came back. Only writing, no decision
// below depends on it.
struct RtcStore {
  uint32_t read(unsigned i) { return platformWifiLogRead(i); }
  void write(unsigned i, uint32_t v) { platformWifiLogWrite(i, v); }
};
static RtcStore               g_logStore;
static wifilog::AttemptFilter g_attempt;   // keeps one join attempt to a few events

// With USP_WIFI_LOG 0 (config.h) every journal call below is empty, and the
// compiler leaves it out of the image.
static void logEvent(uint8_t type, uint8_t value) {
  if (USP_WIFI_LOG) wifilog::add(g_logStore, millis() / 1000, type, value);
}

// The radio channel now, for the journal only (0 when the journal is off).
static uint8_t logChannel() { return USP_WIFI_LOG ? uint8_t(WiFi.channel()) : 0; }

// At boot: keep the journal of the earlier runs and note this start.
static void logBoot() {
  if (!USP_WIFI_LOG) return;
  wifilog::begin(g_logStore);
  logEvent(wifilog::kBoot, platformResetCode());
}

static void onStaDisconnected(uint16_t reason) {
  g_assoc = false;
#if defined(ARDUINO_ARCH_ESP8266)
  keepalive::connectionLost();
#endif
  if (reason == 8 || reason == 36) return;   // our own disconnect, see above
  g_lastReason = reason;
  if (USP_WIFI_LOG && g_attempt.disconnect(uint8_t(reason))) logEvent(wifilog::kDisc, uint8_t(reason));
}

#if !defined(ARDUINO_ARCH_ESP32)   // the ESP32 hook below needs none of these
static void onStaConnected(uint8_t channel) {
  g_assoc = true;
  if (USP_WIFI_LOG && g_attempt.associated(channel)) logEvent(wifilog::kAssoc, channel);
}

static void onStaGotIp() {
#if defined(ARDUINO_ARCH_ESP8266)
  g_deadLink.online();
#endif
  if (!USP_WIFI_LOG) return;
  logEvent(wifilog::kGotIp, logChannel());
  g_attempt.reset();   // a later drop is a new story
}

static void onApClient(bool joined) { logEvent(wifilog::kApClient, joined ? 1 : 0); }
#endif

#if defined(ARDUINO_ARCH_ESP32)
// ESP32: one event handler for all Wi-Fi events.
static void netHookEvents() {
  static bool hooked = false;
  if (hooked) return;
  hooked = true;
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    // No journal on the ESP32 (config.h), so only the two events the join
    // code itself needs.
    if (e == ARDUINO_EVENT_WIFI_STA_CONNECTED) g_assoc = true;
    else if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
      onStaDisconnected((uint16_t)info.wifi_sta_disconnected.reason);
  });
}
#else
// The handlers must stay alive for the events to keep coming.
static WiFiEventHandler g_evConnected, g_evDisconnected, g_evGotIp, g_evApJoin, g_evApLeave;
static void netHookEvents() {
  if (g_evDisconnected) return;
  g_evConnected = WiFi.onStationModeConnected(
      [](const WiFiEventStationModeConnected& e) { onStaConnected(e.channel); });
  g_evDisconnected = WiFi.onStationModeDisconnected(
      [](const WiFiEventStationModeDisconnected& e) { onStaDisconnected((uint16_t)e.reason); });
  g_evGotIp = WiFi.onStationModeGotIP([](const WiFiEventStationModeGotIP&) { onStaGotIp(); });
  g_evApJoin = WiFi.onSoftAPModeStationConnected(
      [](const WiFiEventSoftAPModeStationConnected&) { onApClient(true); });
  g_evApLeave = WiFi.onSoftAPModeStationDisconnected(
      [](const WiFiEventSoftAPModeStationDisconnected&) { onApClient(false); });
}
#endif

// Reason codes shared by the ESP8266 SDK and ESP-IDF (200+ are Espressif's own).
// PSTR: on the ESP8266 a plain literal would sit in RAM, which is heap there.
static const char* reasonText(uint16_t r) {
  switch (r) {
    case 2:                             return PSTR("auth timed out");
    case 15: case 202: case 204:        return PSTR("wrong password?");
    case 201:                           return PSTR("network not found");
    case 210: case 211:                 return PSTR("security mode?");
    case 203:                           return PSTR("router refused");
    case 200:                           return PSTR("signal lost");
    default:                            return PSTR("join failed");
  }
}

// Call once an attempt has timed out, before WiFi.disconnect().
static void recordFailure(const String& ssid) {
  char why[24];
  if (g_assoc)            strcpy_P(why, PSTR("no IP (DHCP)"));
  else if (g_lastReason)  strcpy_P(why, reasonText(g_lastReason));
  else                    strcpy_P(why, PSTR("timed out"));
  char buf[64];
  if (g_lastReason && !g_assoc)
    snprintf_P(buf, sizeof(buf), PSTR("%s: %s (%u)"), ssid.c_str(), why, (unsigned)g_lastReason);
  else
    snprintf_P(buf, sizeof(buf), PSTR("%s: %s"), ssid.c_str(), why);
  g_failText = buf;
  g_failSeq++;
  logEvent(wifilog::kFail, g_attempt.disconnects);
  Serial.print(F("[net] join failed, "));
  Serial.println(buf);
}

static void beginJoin(const WifiCred& n) {
  g_lastReason = 0;
  g_assoc = false;
  if (USP_WIFI_LOG) g_attempt.reset();
  // Put the PHY mode and TX power back to the SDK defaults before every join.
  // The SDK keeps its RF settings in flash, so after an install over the stock
  // OTA (no erase_flash) whatever the stock firmware left there stays in force.
  // A SmallTV-ultra was refused by a FRITZ! mesh with reason 203 until this and
  // the boot scan in netBegin() went in together (not tested apart). Setting
  // the defaults changes nothing for a device that already uses them.
  // (ESP8266 only: the ESP32 keeps no RF settings from other firmware.)
  // Keep the radio awake. In the default modem-sleep mode every server reply
  // waits for the next access point beacon (about 100 ms), several times per
  // TLS handshake. The panel runs from mains power, so the extra current
  // (roughly 15-20 mA) does not matter.
  platformWifiRadioDefaults();
  if(!platformSetHostname(g_hostname))Serial.println(F("[net] hostname rejected by SDK"));
  WiFi.begin(n.ssid.c_str(), n.pass.c_str());
}

static void startAP(const Settings& s) {
  g_mode = NET_AP;
  g_setup.begin(millis(), s.wifiCount, g_longJoin);
  // With saved networks keep the station side on, so netLoop can retry them.
  // netLoop drives every attempt itself: the driver's own reconnect would keep
  // the radio scanning off the AP channel between attempts.
  WiFi.setAutoReconnect(false);
  if(!uspmini::settingsUsable(s)){
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    g_apSsid="";
    g_failText="Invalid AP password; repair required";
    ++g_failSeq;
    return;
  }
  WiFi.mode(s.wifiCount ? WIFI_AP_STA : WIFI_AP);
  IPAddress apIP(192, 168, 4, 1);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  const bool valid=uspmini::validApPassword(s.apPass.c_str(),s.apPass.length());
  const bool started=valid&&(s.apPass.length()?
      WiFi.softAP(s.apSsid.c_str(),s.apPass.c_str()):WiFi.softAP(s.apSsid.c_str()));
  if(!started){
    WiFi.softAPdisconnect(true);
    g_apSsid="";
    g_failText=valid?"AP start failed":"Invalid AP password; repair required";
    ++g_failSeq;
    return;
  }
  g_apSsid = s.apSsid;
  logEvent(wifilog::kApStart, logChannel());
  // Captive portal: answer every DNS query with our own IP.
  g_dns.setErrorReplyCode(DNSReplyCode::NoError);
  g_dns.start(53, "*", apIP);
}

// Put the saved networks in the order to try: the ones the scan sees first,
// strongest first; unseen ones (hidden SSIDs or out of range) last, in the
// saved order. `seen[i]` tells whether network i was seen.
// Journal: for each saved network the channel the scan found it on (0 = not
// seen) and its signal, to compare with the setup hotspot's channel later.
static void logScan(const Settings& s, const bool* seen, const int32_t* rssi,
                    const uint8_t* channel) {
  if (!USP_WIFI_LOG) return;
  for (uint8_t i = 0; i < s.wifiCount; i++) {
    logEvent(wifilog::kSeen, seen[i] ? channel[i] : 0);
    if (seen[i]) logEvent(wifilog::kRssi, uint8_t(rssi[i] < -255 ? 255 : -rssi[i]));
  }
}

static void scanOrder(const Settings& s, uint8_t* order, bool* seen) {
  int32_t rssi[MAX_WIFI_NETS];
  uint8_t channel[MAX_WIFI_NETS] = {0};
  for (uint8_t i = 0; i < s.wifiCount; i++) { rssi[i] = -32768; seen[i] = false; }
  int found = WiFi.scanNetworks();
  // All networks heard: tells a deaf radio (0) from a missing router.
  logEvent(wifilog::kFound, uint8_t(found < 0 ? 255 : found > 254 ? 254 : found));
  for (int a = 0; a < found; a++)
    for (uint8_t i = 0; i < s.wifiCount; i++)
      if (WiFi.SSID(a) == s.wifi[i].ssid && WiFi.RSSI(a) > rssi[i]) {
        rssi[i] = WiFi.RSSI(a);
        if (USP_WIFI_LOG) channel[i] = uint8_t(WiFi.channel(a));
        seen[i] = true;
      }
  WiFi.scanDelete();
  logScan(s, seen, rssi, channel);
  bool used[MAX_WIFI_NETS] = {false};
  for (uint8_t k = 0; k < s.wifiCount; k++) {
    int best = -1;
    for (uint8_t i = 0; i < s.wifiCount; i++) {
      if (used[i]) continue;
      if (best < 0 ||
          (seen[i] && !seen[best]) ||
          (seen[i] == seen[best] && rssi[i] > rssi[best])) best = i;
    }
    used[best] = true;
    order[k] = (uint8_t)best;
  }
}

// Join one network and wait up to `budgetMs` for the connection, plus one
// extra wait when the router accepted the panel but gave no address yet.
// Joined network `index`: from now on the panel is in station mode and
// announces itself on the home network (mDNS).
static void enterStation(uint8_t index) {
  g_failText = "";
  g_curNet = (int8_t)index;
  g_mode = NET_STA;
  if (MDNS.begin(g_hostname)) MDNS.addService("http", "tcp", 80);
}

// A setup-mode try joined: turn the hotspot off and go on in station mode
// without a restart (issue 393). The alert check gets its memory first: when
// too little is free after the hotspot is gone, or the link went away with
// it, the caller restarts the panel as before, which gives it clean memory.
// The journal notes the free memory ("keep" in KB); a following "restart"
// line says why the join was not kept (2 memory, 5 link lost).
static uspmini::KeepJoin keepSetupJoin() {
  g_dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);   // normal mode: the driver reconnects itself
  const uint32_t heap = platformFreeHeap();
  logEvent(wifilog::kKeep, uint8_t(heap / 1024 > 255 ? 255 : heap / 1024));
  // 4096: the receive buffer of the alert check (MiniClient.cpp).
  const bool room = uspmini::roomToKeepJoin(heap, platformMaxFreeBlock(),
                                            tlsFreeNeed(4096), tlsBlockNeed(4096));
  const uspmini::KeepJoin result =
      uspmini::keepJoinDecision(room, WiFi.status() == WL_CONNECTED);
  if (result != uspmini::KeepJoin::Keep) return result;
  enterStation(uint8_t(g_setup.network()));
  g_apSsid = "";
  Serial.println(F("[net] setup-mode retry joined, kept without restart"));
  return result;
}

// On success the panel switches to station mode and announces itself.
static bool tryJoin(const WifiCred& n, uint8_t index, uint32_t budgetMs,
                    void (*onProgress)(const char*)) {
  if (onProgress) {
    char msg[48];
    USP_SNPRINTF(msg, sizeof(msg), "WiFi: %s", n.ssid.c_str());
    onProgress(msg);
  }
  logEvent(wifilog::kJoin, index);
  beginJoin(n);
  uspmini::WifiRetryPolicy attempt;
  attempt.start(millis(), budgetMs);
  while (WiFi.status() != WL_CONNECTED) {
    const uint32_t now = millis();
    if (attempt.expired(now) && !attempt.extendDhcp(now, g_assoc)) break;
    delay(200);
    yield();
  }
  if (WiFi.status() != WL_CONNECTED) {
    recordFailure(n.ssid);
    WiFi.disconnect();
    delay(100);
    return false;
  }
  enterStation(index);
  if (onProgress) onProgress(WiFi.localIP().toString().c_str());
  return true;
}

// Stop all networking when the saved settings could not be verified.
static void netDisable() {
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_OFF);
  g_mode = NET_AP;
  g_apSsid = "";
  g_failText = "Config integrity unavailable";
  ++g_failSeq;
  g_retryAllowed = false;
}

void netBegin(const Settings& s, void (*onProgress)(const char*)) {
  g_cfg = &s;
  logBoot();
  uint8_t mac[6]={};
  const bool haveMac=platformReadStationMac(mac);
  if(!uspmini::resolveHostname(s.hostname.c_str(),FW_HOST_MODEL,
                               haveMac?mac:nullptr,g_hostname))
    Serial.println(F("[net] station MAC unavailable; using fallback hostname"));
  WiFi.persistent(false);
  if (s.integrityFailed) { netDisable(); return; }
  WiFi.setAutoReconnect(true);
  platformSetHostname(g_hostname);
  netHookEvents();
  if (s.wifiCount == 0) {
    if (onProgress) onProgress("No WiFi saved");
    startAP(s);
    return;
  }
  WiFi.mode(WIFI_STA);
  // Scan once (blocking is fine here, only the boot screen is up).
  if (onProgress) onProgress("Scanning...");
  uint8_t order[MAX_WIFI_NETS] = {0};
  bool seen[MAX_WIFI_NETS] = {false};
  // With one network the scan still runs (about 2 s at boot): part of the
  // fix for the 203 refusal described in beginJoin(). Its result does not
  // shorten the join of a single network.
  scanOrder(s, order, seen);
  if (s.wifiCount == 1) seen[0] = true;
  g_longJoin = 0;
  for (uint8_t i = 0; i < s.wifiCount; i++)
    if (seen[i]) g_longJoin |= uint8_t(1u << i);
  for (uint8_t k = 0; k < s.wifiCount; k++) {
    // Unseen networks get a shorter timeout each.
    const uint32_t budget = seen[order[k]] ? uspmini::kWifiJoinBudgetMs
                                           : uspmini::kWifiUnseenBudgetMs;
    if (tryJoin(s.wifi[order[k]], order[k], budget, onProgress)) return;
  }
  if (onProgress) onProgress("WiFi failed -> AP");
  startAP(s);
}

// Restarts the panel for `why`: planned, so it does not count as a crash.
static void restartOnPurpose(RestartWhy why) {
  platformQuickBootClear();
  platformNoteRestart(why);
  delay(100);
  ESP.restart();
}

#if defined(ARDUINO_ARCH_ESP8266)
// Wi-Fi still says "connected", but the router confirms nothing: drop the
// connection and join the same network again (DeadLinkRecovery.h).
static void recoverDeadLink(bool connected) {
  switch (g_deadLink.step(millis(), connected, keepalive::connectionDead())) {
    case uspmini::DeadLinkStep::Rejoin: {
      keepalive::connectionLost();
      g_lastReconnect = millis();
      const bool accepted = WiFi.reconnect();
      g_deadLink.rejoined(accepted);
      if (accepted) logEvent(wifilog::kJoin, uint8_t(g_curNet));
      break;
    }
    case uspmini::DeadLinkStep::Restart:
      netLogRestart(wifilog::kByDeadLink);
      restartOnPurpose(RestartWhy::WifiStuck);
      break;
    case uspmini::DeadLinkStep::None:
      break;
  }
}
#endif

void netLoop() {
  if(g_cfg&&g_cfg->integrityFailed)return;
  if (g_mode == NET_AP) {
    g_dns.processNextRequest();
    // Retry the saved networks in the background. Joining moves the radio to
    // the router's channel, which drops anyone on the setup AP, so wait while
    // a person uses it (hotspotInUse() in MiniWifiRetryPolicy.h). A device
    // that only sits on the hotspot does not stop the tries. A successful
    // join is kept and the panel goes on in station mode; it restarts into
    // the normal boot path only when memory is short or the link is lost
    // (keepSetupJoin()).
    if (!g_retryAllowed || !g_cfg || !g_cfg->wifiCount) return;
    const bool busy = uspmini::hotspotInUse(millis(), WiFi.softAPgetStationNum(),
                                            webPortalUsedAt());
    switch (g_setup.step(millis(), busy, WiFi.status() == WL_CONNECTED, g_assoc)) {
      case uspmini::SetupStep::Join:
        g_curNet = (int8_t)g_setup.network();
        logEvent(wifilog::kChannel, logChannel());              // the hotspot's channel now
        logEvent(wifilog::kJoin, uint8_t(0x80 | g_curNet));      // +128: setup-mode retry
        beginJoin(g_cfg->wifi[g_curNet]);
        break;
      case uspmini::SetupStep::Fail:
        recordFailure(g_cfg->wifi[g_setup.network()].ssid);
        WiFi.disconnect();
        break;
      case uspmini::SetupStep::Abort:
        WiFi.disconnect();
        break;
      case uspmini::SetupStep::Restart: {
        const uspmini::KeepJoin kept = keepSetupJoin();
        if (kept == uspmini::KeepJoin::Keep) break;
        Serial.println(F("[net] setup-mode retry joined, rebooting"));
        netLogRestart(kept == uspmini::KeepJoin::LowMemory ? wifilog::kByRetry
                                                           : wifilog::kByLinkLost);
        restartOnPurpose(RestartWhy::Wifi);
        break;
      }
      case uspmini::SetupStep::None:
        break;
    }
    return;
  }
  // STA: keep mDNS alive, nudge reconnect if we dropped. After a long outage
  // rotate through the other saved networks. Never scan here — it would block
  // the display loop and the web server; WiFi.begin is fire-and-forget and its
  // status is picked up on later passes.
  platformMdnsUpdate();
  const bool connected = WiFi.status() == WL_CONNECTED;
#if defined(ARDUINO_ARCH_ESP8266)
  recoverDeadLink(connected);
#endif
  if (connected) {
    g_downSince = 0;
    return;
  }
  if (!g_downSince) g_downSince = millis();
  if (millis() - g_lastReconnect > 10000) {
    g_lastReconnect = millis();
    if (g_cfg && g_cfg->wifiCount > 1 && millis() - g_downSince > 45000) {
      g_curNet = (int8_t)((g_curNet + 1) % g_cfg->wifiCount);
      beginJoin(g_cfg->wifi[g_curNet]);
      g_downSince = millis();   // give this candidate its own window before rotating on
    } else {
      WiFi.reconnect();         // first ~45 s: keep nudging the current network
    }
  }
}

const char* netHostname() { return g_hostname; }
NetMode netMode()      { return g_mode; }
bool    netConnected() { return g_mode == NET_STA && WiFi.status() == WL_CONNECTED; }

uint32_t netIPv4() {
  if(g_mode==NET_STA&&!netConnected())return 0;
  const IPAddress ip=g_mode==NET_AP?WiFi.softAPIP():WiFi.localIP();
  return (uint32_t(ip[0])<<24)|(uint32_t(ip[1])<<16)|(uint32_t(ip[2])<<8)|ip[3];
}
String netIP() {
  return (g_mode == NET_AP) ? WiFi.softAPIP().toString()
                            : WiFi.localIP().toString();
}

String netSSID() {
  return (g_mode == NET_AP) ? g_apSsid : WiFi.SSID();
}

int netRSSI() {
  return (g_mode == NET_STA) ? WiFi.RSSI() : 0;
}

void        netAllowRetry(bool on) { g_retryAllowed = on; }
int netApClients() { return WiFi.softAPgetStationNum(); }

bool netApAvailable() { return g_mode == NET_AP && g_apSsid.length() != 0; }
const char* netFailReason() { return g_failText.c_str(); }
uint16_t    netFailSeq()    { return g_failSeq; }

#if USP_WIFI_LOG
void netLogRestart(uint8_t cause) { logEvent(wifilog::kRestart, cause); }
unsigned netLogCount() { return wifilog::count(g_logStore); }
void netLogText(unsigned i, char* buf, unsigned size) {
  wifilog::text(wifilog::at(g_logStore, i), buf, size);
}
#endif
