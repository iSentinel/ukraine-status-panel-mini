#include "Net.h"
#include "MiniWifiRetryPolicy.h"
#include "MiniApPolicy.h"
#include "MiniHostname.h"
#include "MiniSettingsIntegrity.h"
#include "Platform.h"
#include "BuildInfo.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#include <DNSServer.h>

static NetMode     g_mode = NET_AP;
static DNSServer   g_dns;
static char        g_hostname[uspmini::kHostnameCapacity]="usp-mini";
static String      g_apSsid;
static uint32_t    g_lastReconnect = 0;
static const Settings* g_cfg = nullptr;  // for runtime failover between saved networks
static int8_t      g_curNet = -1;        // settings index of the joined network
static uint32_t    g_downSince = 0;      // 0 = connected; else millis() the drop began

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
// networks again in the background (AP+STA), one at a time.
static const uint32_t kJoinBudgetMs   = 30000;  // per network the scan can see
static const uint32_t kUnseenBudgetMs = 8000;   // per hidden / out-of-range network
// Time limit of the running setup-mode attempt, or the pause before the next
// one (MiniWifiRetryPolicy.h).
static uspmini::WifiRetryPolicy g_apRetry;
static bool        g_attemptActive = false; // a setup-mode attempt is running
static bool        g_retryAllowed = true;   // off in safe mode, see netAllowRetry()
// Whether the boot scan saw each network. A retry gets the same budget the boot
// join gave it: a longer one would join here, reboot, fail the shorter boot
// join again, and cycle like that forever.
static bool        g_seen[MAX_WIFI_NETS];
// Whether the boot scan really found each network. Differs from g_seen for a
// single saved network, which always gets the long join budget.
static bool        g_inRange[MAX_WIFI_NETS];

// Plan the next setup-mode attempt. A network the boot scan did not find (a
// router that is still starting after a power cut) is tried again soon. One
// that was found and still refused the panel (wrong password, no address)
// keeps the long pause: every attempt takes the radio off the hotspot
// channel, and the owner needs the hotspot to fix the settings.
static void scheduleRetry() {
  bool soon = false;
  if (g_cfg && g_cfg->wifiCount)
    soon = !g_inRange[(g_curNet + 1) % g_cfg->wifiCount];
  g_apRetry.retryLater(millis(), soon);
}

static void onStaDisconnected(uint16_t reason) {
  g_assoc = false;
  if (reason != 8 && reason != 36) g_lastReason = reason;
}

#if defined(ARDUINO_ARCH_ESP32)
// ESP32: one event handler for all Wi-Fi events.
static void netHookEvents() {
  static bool hooked = false;
  if (hooked) return;
  hooked = true;
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    if (e == ARDUINO_EVENT_WIFI_STA_CONNECTED) g_assoc = true;
    else if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
      onStaDisconnected((uint16_t)info.wifi_sta_disconnected.reason);
  });
}
#else
static WiFiEventHandler g_evConnected, g_evDisconnected;   // must stay alive
static void netHookEvents() {
  if (g_evDisconnected) return;
  g_evConnected = WiFi.onStationModeConnected(
      [](const WiFiEventStationModeConnected&) { g_assoc = true; });
  g_evDisconnected = WiFi.onStationModeDisconnected(
      [](const WiFiEventStationModeDisconnected& e) { onStaDisconnected((uint16_t)e.reason); });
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
  Serial.print(F("[net] join failed, "));
  Serial.println(buf);
}

static void beginJoin(const WifiCred& n) {
  g_lastReason = 0;
  g_assoc = false;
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
    scheduleRetry();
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
    scheduleRetry();
    return;
  }
  g_apSsid = s.apSsid;
  // Captive portal: answer every DNS query with our own IP.
  g_dns.setErrorReplyCode(DNSReplyCode::NoError);
  g_dns.start(53, "*", apIP);
  scheduleRetry();
}

// Put the saved networks in the order to try: the ones the scan sees first,
// strongest first; unseen ones (hidden SSIDs or out of range) last, in the
// saved order. `seen[i]` tells whether network i was seen.
static void scanOrder(const Settings& s, uint8_t* order, bool* seen) {
  int32_t rssi[MAX_WIFI_NETS];
  for (uint8_t i = 0; i < s.wifiCount; i++) { rssi[i] = -32768; seen[i] = false; }
  int found = WiFi.scanNetworks();
  for (int a = 0; a < found; a++)
    for (uint8_t i = 0; i < s.wifiCount; i++)
      if (WiFi.SSID(a) == s.wifi[i].ssid && WiFi.RSSI(a) > rssi[i]) {
        rssi[i] = WiFi.RSSI(a);
        seen[i] = true;
      }
  WiFi.scanDelete();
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
// On success the panel switches to station mode and announces itself.
static bool tryJoin(const WifiCred& n, uint8_t index, uint32_t budgetMs,
                    void (*onProgress)(const char*)) {
  if (onProgress) {
    char msg[48];
    USP_SNPRINTF(msg, sizeof(msg), "WiFi: %s", n.ssid.c_str());
    onProgress(msg);
  }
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
  g_failText = "";
  g_curNet = (int8_t)index;
  g_mode = NET_STA;
  if (MDNS.begin(g_hostname)) MDNS.addService("http", "tcp", 80);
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
  // shorten the join of a single network, it only tells the setup-mode
  // retry whether the router was there (scheduleRetry).
  scanOrder(s, order, seen);
  for (uint8_t i = 0; i < s.wifiCount; i++) {
    g_inRange[i] = seen[i];
    if (s.wifiCount == 1) seen[i] = true;
    g_seen[i] = seen[i];
  }
  for (uint8_t k = 0; k < s.wifiCount; k++) {
    // Unseen networks get a shorter timeout each.
    const uint32_t budget = seen[order[k]] ? kJoinBudgetMs : kUnseenBudgetMs;
    if (tryJoin(s.wifi[order[k]], order[k], budget, onProgress)) return;
  }
  if (onProgress) onProgress("WiFi failed -> AP");
  startAP(s);
}

void netLoop() {
  if(g_cfg&&g_cfg->integrityFailed)return;
  if (g_mode == NET_AP) {
    g_dns.processNextRequest();
    // Retry the saved networks in the background. Joining moves the radio to
    // the router's channel, which drops anyone on the setup AP, so wait while
    // a client is connected. A successful join reboots: the normal boot path
    // then brings everything up in station mode.
    if (!g_retryAllowed || !g_cfg || !g_cfg->wifiCount) return;
    bool busy = WiFi.softAPgetStationNum() > 0;
    if (g_attemptActive) {
      if (WiFi.status() == WL_CONNECTED) {
        Serial.println(F("[net] setup-mode retry joined, rebooting"));
        platformQuickBootClear();   // a planned restart, not a crash
        delay(100);
        ESP.restart();
      }
      const uint32_t now = millis();
      // Associated, only the address is missing: wait once more (the boot
      // join gives the same extra wait, see tryJoin).
      if (!busy && g_apRetry.extendDhcp(now, g_assoc)) return;
      if (busy || g_apRetry.expired(now)) {
        if (!busy) recordFailure(g_cfg->wifi[g_curNet].ssid);
        WiFi.disconnect();
        g_attemptActive = false;
        scheduleRetry();
      }
    } else if (!busy && g_apRetry.expired(millis())) {
      g_curNet = (int8_t)((g_curNet + 1) % g_cfg->wifiCount);
      beginJoin(g_cfg->wifi[g_curNet]);
      g_apRetry.start(millis(), g_seen[g_curNet] ? kJoinBudgetMs : kUnseenBudgetMs);
      g_attemptActive = true;
    }
    return;
  }
  // STA: keep mDNS alive, nudge reconnect if we dropped. After a long outage
  // rotate through the other saved networks. Never scan here — it would block
  // the display loop and the web server; WiFi.begin is fire-and-forget and its
  // status is picked up on later passes.
  platformMdnsUpdate();
  if (WiFi.status() == WL_CONNECTED) {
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
