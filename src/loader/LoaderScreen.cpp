// LoaderScreen.cpp — the loader's screens. See LoaderScreen.h.
#include "LoaderScreen.h"
#include <Arduino_GFX_Library.h>
#include "Gfx.h"
#include "MiniSetup.h"
#include "LoaderConfig.h"

namespace loader {

// Progress bar: a frame and a green fill inside it.
constexpr int kBarX = 20, kBarY = 100, kBarW = 200, kBarH = 20;

// Remembered for the failure screen, which repeats where to go.
static String g_homeIp;

// The panel settings that gfxBegin() reads, with the factory values of the
// main firmware. The loader has no settings file of its own.
static Settings screenSettings() {
  Settings s{};
  s.brightness = DEFAULT_BRIGHTNESS;
  s.backlightInverted = TFT_BL_DEFAULT_INVERTED;
  s.rotation = 0;
  s.display.colorOrder = DEFAULT_COLOR_ORDER;
  s.display.invert = DEFAULT_COLOR_INVERT;
  s.display.rGain = s.display.gGain = s.display.bGain = DEFAULT_COLOR_GAIN;
  return s;
}

void screenBegin() {
  gfxBegin(screenSettings());
  gfxBoot("USP-mini", "loader " FW_VERSION);
}

void screenHome(const String& homeIp) {
  g_homeIp = homeIp;
  char caption[48];
  if (homeIp.length())
    snprintf(caption, sizeof(caption), "Home Wi-Fi: http://%s", homeIp.c_str());
  else
    snprintf(caption, sizeof(caption), "Scan to join, then open:");
  gfxQrScreen("USP-mini LOADER", kNetwork, uspmini::kLoaderQrRows, caption, kApUrl);
}

void screenBusy() {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered("INSTALLING", 40, 3, C_WHITE);
  gfx->drawRect(kBarX, kBarY, kBarW, kBarH, C_WHITE);
  gfxDrawCentered("Do not unplug", 190, 2, C_YELLOW);
  screenProgress(0);
}

void screenProgress(uint8_t percent) {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  if (percent > 100) percent = 100;
  gfx->fillRect(kBarX + 1, kBarY + 1, (kBarW - 2) * percent / 100, kBarH - 2, C_GREEN);
  char text[8];
  snprintf(text, sizeof(text), "%u%%", percent);
  gfx->fillRect(80, 134, 80, 16, C_BLACK);   // clear the old number
  gfxDrawCentered(text, 134, 2, C_WHITE);
}

void screenFailed(const char* code) {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered("NOT INSTALLED", 30, 2, C_RED);
  gfxDrawCentered(code, 64, gfxFitSize(code, 232, 2), C_WHITE);
  gfxDrawCentered("Nothing was changed.", 100, 1, C_GRAY);
  gfxDrawCentered("Try again:", 140, 2, C_GRAY);
  gfxDrawCentered(kApUrl, 166, 2, C_GREEN);
  if (g_homeIp.length()) gfxDrawCentered(g_homeIp.c_str(), 196, 2, C_GREEN);
}

void screenDone() {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  gfx->fillRect(0, 130, 240, 110, C_BLACK);
  gfxDrawCentered("Done, restarting", 150, 2, C_GREEN);
  // The boot loader copies the new firmware into place after the restart;
  // the screen may stay dark for up to half a minute meanwhile.
  gfxDrawCentered("Do not unplug for 1 minute", 190, 1, C_YELLOW);
}

}  // namespace loader
