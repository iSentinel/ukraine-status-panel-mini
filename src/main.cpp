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
#include "CrashRestart.h"
#include "LoopDiag.h"
#include "Gfx.h"
#include "AmoledInput.h"
#include "WebPortal.h"
#include "MiniMode.h"
#include "MiniPowerLayout.h"  // comparesPower()
#include "MiniMqtt.h"
#include "MiniHistory.h"
#include "MiniDiag.h"
#include "MiniAida64.h"
#include "MiniAlertRelay.h"
#include "Clock.h"
#include "SunTimes.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash

static Settings g_settings;
static String   g_resetReason;        // why the chip last reset (diagnostics)
static RestartWhy g_restartWhy = RestartWhy::Restart;   // the same for the owner
static bool     g_safeMode = false;   // last reset was an exception -> don't re-enter the crash
static bool     g_crashed = false;    // safe mode because of a crash: left by a restart
static bool     g_rescue = false;     // restart loop: factory settings, hotspot and update only
static char     g_epcStr[16] = "";
static char     g_addrStr[16] = "";
static int g_lastBr = -1;        // last effective brightness written (-1 = none yet)
// Backlight level from Home Assistant (MQTT command), 0..100 %, used
// instead of the saved level until the settings are saved again or the
// panel restarts. -1: none, the saved level counts.
static int8_t g_askedBr = -1;
#if HAS_LDR
static uint32_t g_lastAutoBr = 0;
static uint8_t  g_ldrCache   = DEFAULT_BRIGHTNESS;   // last LDR reading (2 s cadence)
#endif

// Single brightness resolver: night mode overrides auto-brightness overrides the
// manual level. Only writes the PWM when the effective target changes.
// The order is in resolveBrightness() (SunTimes.cpp), which the native tests
// cover. The result is in backlight steps (0..255) so the sun fade can move as
// finely as the PWM allows.
// Backlight level asked for, 0..100 %: from Home Assistant when it sent
// one (MiniMqttCommand.h), otherwise the saved one.
uint8_t appBrightnessPct() {
  return g_askedBr >= 0 ? uint8_t(g_askedBr) : g_settings.brightness;
}

static uint8_t appEffectiveBrightness() {
  BrightnessInputs in = {};
  in.sliderPct = appBrightnessPct();
  in.nightActive = clockNightActive();
  in.nightPct = g_settings.clock.nightLevel;
  in.overlap = g_settings.clock.sunOverlap;
  in.sunValid = clockSunSteps(g_settings, brightnessSteps(in.sliderPct), in.sunSteps);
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
#if USP_MINI_SAVING
  in.saving = g_miniMode.saving().state() == uspmini::Saving::Battery;
  in.savingPct = g_settings.clock.miniSaveLevel;
#endif
  if (!g_safeMode && g_miniMode.alertAttention()) {
#if USP_SQUARE_SCREEN
    const uint8_t usual = resolveBrightness(in);
#endif
    in.wake = true;
    in.sliderPct = max<uint8_t>(in.sliderPct, 35);
#if USP_SQUARE_SCREEN
    return g_miniMode.alertSteps(resolveBrightness(in), usual);
#endif
  }
#if USP_SQUARE_SCREEN
  if (!g_safeMode) return g_miniMode.idleSteps(resolveBrightness(in));
#endif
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

// A backlight level from Home Assistant (MQTT command "brightness"). Night
// mode and the light sensor still decide as for the saved level, and an
// alert still raises it (appEffectiveBrightness()).
void appSetBrightnessPct(uint8_t pct) {
  g_askedBr = int8_t(pct > 100 ? 100 : pct);
  appApplyBrightness();
}

// Exposed to the web portal (/api/status) so the last reset reason is visible.
const char* appResetReason() { return g_resetReason.c_str(); }
RestartWhy appRestartWhy() { return g_restartWhy; }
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
  g_askedBr = -1;   // saved settings win over a level from Home Assistant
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
  Serial.println(F("[boot] restart loop: rescue mode"));
  g_safeMode = true;              // no screens, no data downloads
  g_settings.setDefaults();       // in memory only: the file system stays unmounted
  // Hardware random number, mixed with the start-up time for good measure.
  char pass[16];
  USP_SNPRINTF(pass, sizeof(pass), "usp-%08lx",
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

// Called from loop() in rescue mode and after a crash: leave them by a
// normal restart. Rescue mode ends once nobody has used the hotspot for
// kRescueIdleMs (an update needs a joined device, so a running update is
// never cut off). The time after a crash is in CrashRestart.h.
static void leaveIdleRescue() {
  static uint32_t lastUsed = 0;
  if (!g_rescue && !g_crashed) return;
  const uint32_t now = millis();
  if (netApClients() > 0) lastUsed = now;
  if (g_rescue) {
    if (now - lastUsed < kRescueIdleMs) return;
  } else if (webPortalTakingLargeBody() ||   // settings are arriving: at most 3 s
             !uspmini::crashRestartDue(now, g_setupDoneMs, max(lastUsed, webPortalUsedAt()))) {
    return;
  }
  Serial.println(F("[boot] idle, restarting normally"));
  netLogRestart(wifilog::kByRescue);
  platformQuickBootClear();
  platformNoteRestart(g_rescue ? RestartWhy::RescueEnd : RestartWhy::AfterCrash);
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
  // Keep the registers/uptime of an abnormal reset in RTC memory.
  g_restartWhy = platformRestartWhy(platformCrashRecordBegin());
  Serial.print(F("[boot] reset reason: "));
  Serial.print(pr.reason);
  Serial.print(F(", "));
  Serial.println(FPSTR(restartName(g_restartWhy)));

  if (pr.wasCrash) {
    g_safeMode = true;                   // crashed last boot -> stay out of the crash path
    strlcpy(g_epcStr,  pr.epc,  sizeof(g_epcStr));
    strlcpy(g_addrStr, pr.addr, sizeof(g_addrStr));
    char rich[80];
    USP_SNPRINTF(rich, sizeof(rich), "%s epc %s addr %s", pr.reason.c_str(),
             g_epcStr[0] ? g_epcStr : "-", g_addrStr[0] ? g_addrStr : "-");
    g_resetReason = rich;
  } else {
    g_resetReason = pr.reason;
  }

  Serial.println(F("[boot] settings"));
  loadSettingsOrRescue();

  if (settingsMounted()) g_miniMode.loadNews();

  Serial.println(F("[boot] display"));
  gfxBegin(g_settings);
  if(!gfxDev()){
    // A reported display failure must not enter normal rendering.
    g_safeMode=true;
    Serial.println(F("[boot] display init failed; safe mode"));
  }
  // Without a display a restart would not help: the panel stays reachable.
  g_crashed = pr.wasCrash && gfxDev();
  gfxBoot(g_rescue ? "Rescue" : g_safeMode ? "Crashed" : FW_NAME, FW_VERSION_FULL);

#if USP_SQUARE_SCREEN
  if (!uspmini::amoledInputBegin()) Serial.println(F("[boot] no touch and battery"));
#endif

  Serial.println(F("[boot] net"));
  netAllowRetry(!g_safeMode);   // a retry's reboot would clear the crash flag
  netBegin(g_settings, bootProgress);
  // Start time sync now that Wi-Fi is up. Skipped after a crash, so a fault
  // here cannot cause a restart loop before the web page is available.
  if (!g_safeMode) clockReapply(g_settings);

#if USP_MINI_DIAG_REPORTS
  uspmini::miniDiag.begin(g_restartWhy == RestartWhy::Crash || g_restartWhy == RestartWhy::Frozen);
#endif

  Serial.println(F("[boot] web"));
  webPortalBegin(g_settings);

  Serial.println(F("[boot] done"));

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
#if USP_MINI_DIAG_REPORTS
    // Whoever sees the panel must know which firmware it is.
    gfxMessage("DIAGNOSTIC", "sends reports", C_YELLOW);
    delay(2500);
#endif
  }
  g_setupDoneMs = millis();   // the confirmation time counts from here
}

void loop() {
  markStableStart();
  leaveIdleRescue();
#if USP_MINI_PORTAL_DIAG
  ++loopdiag::totals().passes;
#endif
  {
    loopdiag::Scope timed(loopdiag::Net);
    netLoop();
    platformDropClosedConnections();   // before the alert check, which needs the memory
  }
  { loopdiag::Scope timed(loopdiag::Web); webPortalLoop(); }

  if (webPortalRebootDue()) {
    // A restart asked for in the web page (settings, firmware update) is not
    // a crash, so it must not count toward rescue mode.
    netLogRestart(wifilog::kByWebPage);
    platformQuickBootClear();
#if USP_MINI_HISTORY
    uspmini::miniHistory.beforeRestart();
#endif
#if USP_MINI_POWER
    uspmini::miniClient.savePowerDayNow();
#endif
    platformNoteRestart(webPortalRebootWhy());
    delay(120);
    ESP.restart();
  }

  if (g_safeMode) {
#if USP_MINI_AIDA64
    uspmini::aida64Suspend();
#endif
    delay(5);
    return;  // crashed last boot: web UI stays up for OTA recovery, no rendering
  }

  if (netMode() == NET_AP) {
#if USP_MINI_AIDA64
    uspmini::aida64Suspend();
#endif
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
#if USP_MINI_ALERT_RELAY
  uspmini::relayService(g_settings.alertRelay.get());
#endif
#if USP_MINI_AIDA64
  IPAddress aidaAddress;
  const bool aidaEnabled = g_settings.aida64.enabled &&
      aidaAddress.fromString(g_settings.aida64.host);
  {
    loopdiag::Scope timed(loopdiag::Aida64);
    uspmini::aida64Service(aidaEnabled, aidaAddress, g_settings.aida64.port);
  }
#endif
#if USP_MINI_MQTT
  // Optional MQTT / Home Assistant report: after the screens, and only in
  // a free moment before the next alert check (MiniMqtt.h).
  { loopdiag::Scope timed(loopdiag::Mqtt); uspmini::miniMqtt.service(g_settings); }
#endif
#if USP_MINI_HISTORY
  uspmini::miniHistory.service(g_settings);   // the history of events, when switched on
#endif
#if USP_MINI_DIAG_REPORTS
  uspmini::miniDiag.service(g_settings);
#endif
#if USP_MINI_POWER
  uspmini::miniClient.servicePowerDay(uspmini::comparesPower(g_settings.clock.miniPowerLayout));
#endif
  delay(5);
}
