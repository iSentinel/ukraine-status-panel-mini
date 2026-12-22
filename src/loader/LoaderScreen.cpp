// LoaderScreen.cpp — the loader's screens. See LoaderScreen.h.
#include "LoaderScreen.h"
#include <Arduino_GFX_Library.h>
#include "Gfx.h"
#include "MiniSetup.h"
#include "LoaderConfig.h"

namespace loader {

// Progress bar: a frame and a green fill inside it.
constexpr int kBarX = 20, kBarY = 100, kBarW = 200, kBarH = 20;

void screenBegin() {
  const GfxSettings settings = {
      DEFAULT_BRIGHTNESS, TFT_BL_DEFAULT_INVERTED, 0,
      {DEFAULT_COLOR_ORDER, DEFAULT_COLOR_INVERT,
       DEFAULT_COLOR_GAIN, DEFAULT_COLOR_GAIN, DEFAULT_COLOR_GAIN}};
  gfxBegin(settings);
  gfxBoot("USP-mini", "loader " FW_VERSION);
}

void screenHome() {
  gfxQrScreen("USP-mini LOADER", kNetwork, uspmini::kLoaderQrRows,
              "Scan to join, then open:", kApUrl);
}

void screenBusy() {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered("INSTALLING", 40, 3, C_WHITE);
  gfx->drawRect(kBarX, kBarY, kBarW, kBarH, C_WHITE);
  gfxDrawCentered("Do not unplug", 190, 2, C_YELLOW);
  screenProgress(0, 0);
}

void screenProgress(uint8_t previous, uint8_t percent) {
  Arduino_GFX* gfx = gfxDev();
  if (!gfx) return;
  char text[5];
  snprintf_P(text, sizeof(text), PSTR("%u%%"), unsigned(percent));
  // Each upload starts with a cleared bar. Draw only the newly filled columns.
  const int left = (kBarW - 2) * previous / 100;
  const int right = (kBarW - 2) * percent / 100;
  if (right > left)
    gfx->fillRect(kBarX + 1 + left, kBarY + 1, right - left, kBarH - 2, C_GREEN);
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

void screenNoWifi() {
  gfxMessage("NO WI-FI", "Restarting...", C_RED);
}

}  // namespace loader
