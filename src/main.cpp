// Ukraine Status Panel Mini: firmware for the GeekMagic SmallTV Ultra
// (ESP-12F / ESP8266, 240 x 240 screen) and the SDC2 board (ESP32-C2).
//
// The panel shows a clock, the weather, air raid alerts and the planned
// power outage schedule (MiniMode.cpp). This file starts the parts in order
// (settings, screen, Wi-Fi, web page) and runs the main loop.
//
// Based on smalltv-mod. License: WTFPL
#include <Arduino.h>
#include "Platform.h"
#include "config.h"
#include "BuildInfo.h"
#include "BuildId.h"
#include "Settings.h"
#include "MiniSettingsIntegrity.h"   // assignApCredential() for the rescue hotspot
#include "Net.h"
#include "WifiLog.h"   // restart causes for the Wi-Fi journal
#include "Gfx.h"
#include "WebPortal.h"
#include "MiniMode.h"
#include "MiniMqtt.h"
#include "Clock.h"
#include "SunTimes.h"

static Settings g_settings;
static String   g_resetReason;        // why the chip last reset (diagnostics)
static bool     g_safeMode = false;   // last reset was an exception -> don't re-enter the crash
static bool     g_rescue = false;     // restart loop: factory settings, hotspot and update only
static char     g_epcStr[16] = "";
static char     g_addrStr[16] = "";
static int g_lastBr = -1;        // last effective brightness written (-1 = none yet)
#if HAS_LDR
static uint32_t g_lastAutoBr = 0;
static uint8_t  g_ldrCache   = DEFAULT_BRIGHTNESS;   // last LDR reading (2 s cadence)
#endif

// Single brightness resolver: night mode overrides auto-brightness overrides the
// manual level. Only writes the PWM when the effective target changes.
// The order is in resolveBrightness() (SunTimes.cpp), which the native tests
// cover. The result is in backlight steps (0..255) so the sun fade can move as
// finely as the PWM allows.
static uint8_t appEffectiveBrightness() {
  BrightnessInputs in = {};
  in.sliderPct = g_settings.brightness;
  in.nightActive = clockNightActive();
  in.nightPct = g_settings.clock.nightLevel;
  in.overlap = g_settings.clock.sunOverlap;
  in.sunValid = clockSunSteps(g_settings, brightnessSteps(g_settings.brightness), in.sunSteps);
#if HAS_LDR
  if (g_settings.autoBrightness) {
    if (millis() - g_lastAutoBr > 2000) {
      g_lastAutoBr = millis();
      int raw = analogRead(LDR_PIN);
      g_ldrCache = (uint8_t)constrain(raw * 100 / ADC_MAX, 5, 100);
    }
    in.ldrOn = true;
    in.ldrPct = g_ldrCache;
  }
#endif
  if (!g_safeMode && g_miniMode.alertAttention()) {
    in.wake = true;
    in.sliderPct = max<uint8_t>(in.sliderPct, 35);
  }
  return resolveBrightness(in);
}

int appBacklightSteps() { return g_lastBr; }   // last level written, 0..255 (-1: none yet)

// The pin changes only when its output differs (backlightSet() in Gfx.cpp
// compares the whole plan), so a new level and a new "inverted backlight"
// setting both take effect at once.
void appApplyBrightness() {
  const uint8_t t = appEffectiveBrightness();
  g_lastBr = t;
  gfxSetBrightnessSteps(t, g_settings.backlightInverted);
}

// Exposed to the web portal (/api/status) so the last reset reason is visible.
const char* appResetReason() { return g_resetReason.c_str(); }
bool appMiniSafeMode() { return g_safeMode; }

// Called by the web portal after settings are applied: repaint the screen
// with the new settings right away.
void appInvalidate() {
  if (g_safeMode) return;
  g_miniMode.invalidate(g_settings);
}

// Recovery mode must not restart the subsystems skipped at crash boot.
// Settings are already persisted; apply them on a subsequent normal boot.
bool appApplyMiniSettings() {
  if (g_safeMode) return false;
  clockReapply(g_settings);
  appApplyBrightness();
  gfxApplyColors(g_settings);
  appInvalidate();
  return true;
}


// Never display a credential/QR for a setup hotspot that failed to start.
static void showSetupNetwork() {
  if(g_settings.integrityFailed){
    gfxMessage("CONFIG OFF","Service required",C_RED);
    return;
  }
  if(!netApAvailable()){
    gfxMessage("AP OFF","WiFi / service",C_RED);
    return;
  }
  // The exact build on screen: after an update it tells which firmware is
  // really running, even when the panel cannot join the network.
  char build[48];
  uspmini::buildLabel(FW_VERSION_FULL, buildCommit(), build, sizeof(build));
  gfxApInfo(g_settings.apSsid.c_str(), g_settings.apPass.c_str(), netIP().c_str(),
            netFailReason(), build);
}

// Rescue mode. When the panel restarts kRescueBoots times in a row, each
// time before it has run for kStableMs, something in the normal start-up
// (settings, Wi-Fi, a screen) probably makes it crash. It then starts with
// factory settings held only in memory (nothing is written), opens the setup
// hotspot and keeps the web page up for a firmware update. The hotspot gets
// a new random password each time rescue mode starts, shown on the screen
// (and in its QR code). It is not made from the chip number, because that
// number is also sent over the air in the hotspot's address. Only restarts
// by the panel itself count (platformQuickBootCount), not power cuts or
// restarts the user asked for in the web page. After
// kRescueIdleMs with nobody joined to the hotspot, the panel restarts
// normally; a real restart loop brings it back here after 3 more restarts.
static const uint8_t  kRescueBoots  = 3;
static const uint32_t kStableMs     = 30000;
// A new firmware on the SDC2 board is confirmed to its boot loader only
// after it has run this long once setup() has finished, so a firmware that
// fails a little later than at start is still undone. A failed confirmation
// is tried again every kConfirmRetryMs.
static const uint32_t kConfirmMs      = 120000;  // 2 minutes
static const uint32_t kConfirmRetryMs = 60000;   // 1 minute
static uint32_t g_setupDoneMs = 0;               // millis() at the end of setup()
static const uint32_t kRescueIdleMs = 600000;   // 10 minutes

static void loadSettingsOrRescue() {
  g_rescue = platformQuickBootCount() >= kRescueBoots;
  if (!g_rescue) {
    settingsBegin();
    loadSettings(g_settings);
    return;
  }
  Serial.println("[boot] restart loop: rescue mode");
  g_safeMode = true;              // no screens, no data downloads
  g_settings.setDefaults();       // in memory only: the file system stays unmounted
  // Hardware random number, mixed with the start-up time for good measure.
  char pass[16];
  snprintf(pass, sizeof(pass), "usp-%08lx",
           static_cast<unsigned long>(platformRandom() ^ micros()));
  uspmini::assignApCredential(g_settings, pass, strlen(pass));
}

// Called from loop(). After kStableMs of running, this start no longer
// counts toward rescue mode. After kConfirmMs from the end of setup() the
// SDC2 boot loader is also told that this firmware works, so it does not go
// back to the previous one (Platform.h). Setup mode (the setup hotspot)
// counts as working: the loop runs and the web page answers. Not in rescue
// or safe mode, and not when the settings could not be read ("CONFIG OFF"):
// such a firmware should still be undone. An Internet outage does not hold
// the confirmation back.
static void markStableStart() {
  static bool cleared = false, confirmed = false;
  static uint32_t lastTry = 0;
  const uint32_t now = millis();
  if (!cleared && now >= kStableMs) {
    platformQuickBootClear();
    cleared = true;
  }
  if (confirmed || g_safeMode || g_settings.integrityFailed) return;
  if (now - g_setupDoneMs < kConfirmMs) return;
  if (lastTry && now - lastTry < kConfirmRetryMs) return;
  lastTry = now;
  confirmed = platformConfirmFirmware();
}

// Called from loop() in rescue mode: leave it by a normal restart once
// nobody has used the hotspot for kRescueIdleMs (an update needs a joined
// device, so a running update is never cut off).
static void leaveIdleRescue() {
  static uint32_t lastUsed = 0;
  if (!g_rescue) return;
  if (netApClients() > 0) lastUsed = millis();
  if (millis() - lastUsed < kRescueIdleMs) return;
  Serial.println("[rescue] idle, restarting normally");
  netLogRestart(wifilog::kByRescue);
  platformQuickBootClear();
  delay(100);
  ESP.restart();
}

static void bootProgress(const char* msg) {
  gfxBoot(FW_NAME, msg);
}

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println(FW_NAME " " FW_VERSION_FULL);

  // Capture why we (re)booted. On a reboot loop this is the key clue, and the
  // device's UART isn't exposed — so we also show it on screen below. On the
  // ESP8266 we also keep the crash PC (epc1) for addr2line decoding.
  PlatformReset pr = platformResetInfo();
  platformCrashRecordBegin();   // keep the registers/uptime of an abnormal reset in RTC memory
  Serial.print("[boot] reset reason: ");
  Serial.println(pr.reason);

  if (pr.wasCrash) {
    g_safeMode = true;                   // crashed last boot -> stay out of the crash path
    strlcpy(g_epcStr,  pr.epc,  sizeof(g_epcStr));
    strlcpy(g_addrStr, pr.addr, sizeof(g_addrStr));
    char rich[80];
    snprintf(rich, sizeof(rich), "%s epc %s addr %s", pr.reason.c_str(),
             g_epcStr[0] ? g_epcStr : "-", g_addrStr[0] ? g_addrStr : "-");
    g_resetReason = rich;
  } else {
    g_resetReason = pr.reason;
  }

  Serial.println("[boot] settings");
  loadSettingsOrRescue();

  Serial.println("[boot] display");
  gfxBegin(g_settings);
  if(!gfxDev()){
    // A reported display failure must not enter normal rendering.
    g_safeMode=true;
    Serial.println("[boot] display init failed; safe mode");
  }
  gfxBoot(g_rescue ? "Rescue" : g_safeMode ? "Crashed" : FW_NAME, FW_VERSION_FULL);

  Serial.println("[boot] net");
  netAllowRetry(!g_safeMode);   // a retry's reboot would clear the crash flag
  netBegin(g_settings, bootProgress);
  // Start time sync now that Wi-Fi is up. Skipped after a crash, so a fault
  // here cannot cause a restart loop before the web page is available.
  if (!g_safeMode) clockReapply(g_settings);

  Serial.println("[boot] web");
  webPortalBegin(g_settings);

  Serial.println("[boot] done");

  if (netMode() == NET_AP) {
    showSetupNetwork();
  } else if (g_safeMode) {
    // Last boot crashed: show the crash address (persistent) and keep the web
    // server up for OTA recovery — don't enter the render path that crashed.
    gfxCrash(g_epcStr, g_addrStr, netIP().c_str());
  } else {
    // Show which network we joined and how to reach the web UI, long enough to read.
    gfxStaInfo(netSSID().c_str(), netIP().c_str(), netHostname());
    delay(3500);
  }
  g_setupDoneMs = millis();   // the confirmation time counts from here
}

void loop() {
  markStableStart();
  leaveIdleRescue();
  netLoop();
  webPortalLoop();

  if (webPortalRebootDue()) {
    // A restart asked for in the web page (settings, firmware update) is not
    // a crash, so it must not count toward rescue mode.
    netLogRestart(wifilog::kByWebPage);
    platformQuickBootClear();
    delay(120);
    ESP.restart();
  }

  if (g_safeMode) {
    delay(5);
    return;  // crashed last boot: web UI stays up for OTA recovery, no rendering
  }

  if (netMode() == NET_AP) {
    // Setup mode: AP info stays on screen, redrawn when a background retry
    // of the saved networks fails with a new reason.
    static uint16_t shownFail = netFailSeq();
    if (netFailSeq() != shownFail) {
      shownFail = netFailSeq();
      showSetupNetwork();
    }
    delay(5);
    return;
  }

  // Normal mode: night mode and brightness first, then the screens fetch
  // their data and draw themselves.
  clockService(g_settings);
  appApplyBrightness();
#if defined(USP_TOUCH_PIN) && defined(USP_ENABLE_EXPERIMENTAL_TOUCH)
  static uspmini::TouchPolicy touch;
  const auto action=touch.sample(millis(),touchRead(USP_TOUCH_PIN));
  if(action!=uspmini::ScreenAction::None) g_miniMode.requestScreen(action);
#endif
  g_miniMode.service(g_settings);
#if USP_MINI_MQTT
  // Optional MQTT / Home Assistant report: after the screens, and only in
  // a free moment before the next alert check (MiniMqtt.h).
  uspmini::miniMqtt.service(g_settings);
#endif
  delay(5);
}
