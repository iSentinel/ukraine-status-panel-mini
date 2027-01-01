// Gfx.h — shared ST7789 device, drawing primitives, and boot/status screens.
//
// This is the core display layer. The panel screens (MiniMode.cpp) draw on top
// of it via gfxDev() and the text helpers.
#pragma once
#include <Arduino.h>
#include "Settings.h"

class Arduino_GFX;   // fwd-decl: only the drawing .cpp files pull in the full lib

// ---- Shared colors (RGB565) ----------------------------------------------
// The SmallTV variants ship visibly different panels: some run warm, some cold,
// and a few have red and blue swapped in the controller. gfxTint() applies the
// per-channel gain set in the Display tab to every colour on its way to the
// panel, so a unit can be matched to the others without touching each renderer.
uint16_t gfxTint(uint16_t rgb565);

#define C_BLACK  gfxTint(0x0000)
#define C_WHITE  gfxTint(0xFFFF)
#define C_GREEN  gfxTint(0x07E0)
#define C_RED    gfxTint(0xF800)
#define C_GRAY   gfxTint(0x8410)
#define C_DGRAY  gfxTint(0x4208)
#define C_YELLOW gfxTint(0xFFE0)
#define C_BLUE   gfxTint(0x041F)

// ---- Device lifecycle -----------------------------------------------------
void         gfxBegin(const Settings& s);
void         gfxSetBrightness(uint8_t pct, bool inverted);
void         gfxSetBrightnessSteps(uint8_t steps, bool inverted);   // 0..255, the finest the PWM has
// Push the Display tab's colour settings to the panel: MADCTL colour order,
// the inversion bit, and the per-channel gain gfxTint() applies. Callers repaint
// afterwards — already-drawn pixels keep the previous correction.
void         gfxApplyColors(const Settings& s);
Arduino_GFX* gfxDev();                 // shared draw target for the screens
// Write a w x h rectangle in row order. Calls to gfxWindowRow() may group
// consecutive rows and must total w * h pixels before gfxWindowEnd().
// Nothing else may draw between gfxWindowBegin() and gfxWindowEnd(): the display
// library's startWrite()/endWrite() do not nest.
void gfxWindowBegin(int x, int y, int w, int h);
void gfxWindowRow(uint16_t* colours, int w);   // may change `colours`
void gfxWindowEnd();
#if USP_SMALL_PICTURE
// On the glass of 480 x 480 or 640 x 172 points everything above draws into a
// picture of 240 x 240 points in memory. This picture in its new size, and
// the screens made for the glass, go through MiniGlass.h or MiniStrip.h.
const uint16_t* gfxSmall();   // the small picture, row by row
bool gfxSmallChanged();       // true once after something was drawn in it
void gfxShow();   // put the small picture on the glass now
#else
inline void gfxShow() {}   // drawing goes straight to the panel
#endif
#if USP_STRIP_SCREEN
/** Send the whole glass, GLASS_WIDTH x GLASS_HEIGHT points row by row. */
void gfxGlassPicture(const uint16_t* picture);
#elif USP_SQUARE_SCREEN
void gfxGlassBegin(int x, int y, int w, int h);   // as gfxWindowBegin()
void gfxGlassRow(uint16_t* colours, int w);       // may change `colours`
void gfxGlassEnd();
#endif


// ---- Text helpers (built-in 6x8 font, integer scaled) ---------------------
#define GFX_FONT_W 6
#define GFX_FONT_H 8

int     gfxTextW(const char* s, uint8_t size);
void    gfxDrawCentered(const char* s, int y, uint8_t size, uint16_t color);
uint8_t gfxFitSize(const char* s, int maxW, uint8_t maxSize);

// ---- Shared boot / status / diagnostic screens ----------------------------
void gfxBoot(const char* line1, const char* line2);
// `why` (optional): the last failed join, shown in red. `build` (optional):
// the firmware version and commit, shown small at the bottom.
void gfxApInfo(const char* ssid, const char* pass, const char* ip,
               const char* why = nullptr, const char* build = nullptr);
void gfxStaInfo(const char* ssid, const char* ip, const char* host);
// A QR code screen: `title` on top, the network name, the code (a row table
// from MiniSetup.h), a small `caption` (in `captionColor`) and the address
// `url` at the bottom.
void gfxQrScreen(const char* title, const char* ssid, const uint32_t* rows,
                 const char* caption, const char* url,
                 uint16_t captionColor = C_GRAY);
void gfxMessage(const char* title, const char* msg, uint16_t titleColor);
void gfxCrash(const char* epc, const char* addr, const char* ip);  // safe-mode diag
