#pragma once
// Drawing of the New Year look (MiniNewYear.h). Everything is made of
// lines, circles and triangles, so it needs no pictures in flash and no
// memory between two drawings.
//
// Only MiniMode.cpp includes this file. The fonts (MiniSmoothFont.h) are
// tables of the .cpp file that uses them: a second .cpp file with text in
// these fonts would put a second copy of them, 30 KB, into the firmware.
#include "MiniNewYear.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <string.h>

#include "Gfx.h"
#include "MiniFlashLabel.h"  // copyFlashLabel()
#include "MiniFlashText.h"    // USP_SNPRINTF(): format texts stay in flash
#include "MiniSmoothText.h"

namespace uspmini {
namespace {
constexpr uint16_t kGold = 0xFEA0;
constexpr uint16_t kSnow = 0xEF9F;
constexpr uint16_t kWire = 0x4C89;
constexpr uint16_t kFirGreen = 0x2D07;
constexpr uint16_t kTrunk = 0x7A84;
constexpr uint16_t kDigits = 0xEF7D;   // the light grey of the clock digits

constexpr int kGarlandAboveRule = 6;   // the garland replaces the line under the clock
constexpr int kLights = 14;
constexpr int kFirX = 18;              // middle of the left tree, the right one mirrors it
constexpr int kTitleRoom = 178;        // between the trees
constexpr int kFooterTop = 200;        // the alert footer card starts here
constexpr int kFireworksTop = 24;      // rows of the fireworks, under the status dots
constexpr int kFireworksHeight = 52;

// Colours of the lights: red, yellow, green, blue; each one dim and bright.
const uint16_t kLightColors[4][2] PROGMEM = {
    {0x7000, 0xF9A6}, {0x6A80, kGold}, {0x0B02, 0x3F2A}, {0x11B2, 0x4DFF}};

// Colour of light number `i`. Neighbours take turns: one is bright, the
// other dim, and they change places every second.
uint16_t lightColor(int i, int second) {
  uint16_t color;
  memcpy_P(&color, &kLightColors[i & 3][(i + second) & 1], sizeof(color));   // it is in flash
  return gfxTint(color);
}

// How many rows the wire hangs down at column `x`: four arcs, 56 points each.
int wireSag(int x) {
  const int fromMiddle = (x - 8) % 56 - 28;
  return 4 - fromMiddle * fromMiddle / 196;
}

void garlandWire(int y) {
  for (int x = 8; x < 232; ++x) gfxDev()->drawPixel(x, y + wireSag(x), gfxTint(kWire));
}

void garlandLights(int y, int second) {
  for (int i = 0; i < kLights; ++i) {
    const int x = 16 + 16 * i;
    gfxDev()->fillCircle(x, y + wireSag(x) + 4, 3, lightColor(i, second));
  }
}

// Place and size of the trees: smaller when a second clock takes the room.
struct Fir {
  int top;
  int layer;   // height of one of the three layers
};
Fir firFor(const TimeLayout& at) { return at.large ? Fir{27, 11} : Fir{24, 5}; }

// A fir tree around column `x`: trunk, three layers and a star.
void firTree(int x, const Fir& fir) {
  auto* screen = gfxDev();
  screen->fillRect(x - 1, fir.top + 3 * fir.layer, 3, fir.layer / 2 + 1, gfxTint(kTrunk));
  for (int i = 0; i < 3; ++i) {
    const int half = fir.layer * (i + 3) / 5 + 1;
    const int bottom = fir.top + (i + 1) * fir.layer;
    const int top = fir.top + i * fir.layer - (i ? fir.layer / 3 : 0);   // layers overlap
    screen->fillTriangle(x, top, x - half, bottom, x + half, bottom, gfxTint(kFirGreen));
  }
  screen->fillCircle(x, fir.top, 2, gfxTint(kGold));
}

// Four small lights on the tree. They blink together with the garland.
void firLights(int x, const Fir& fir, int second) {
  for (int i = 0; i < 4; ++i) {
    const int side = i & 1 ? fir.layer / 3 : -fir.layer / 3;
    gfxDev()->fillRect(x + side - 1, fir.top + (2 * i + 3) * fir.layer / 4 + 2, 3, 3,
                       lightColor(i, second));
  }
}

// Snow lying on the card of the alert footer. The card itself is not touched.
void footerSnow() {
  for (int x = 12; x < 228; ++x) {
    const int height = 2 + abs(x % 27 - 13) / 4 + abs(x % 38 - 19) / 8;
    gfxDev()->drawFastVLine(x, kFooterTop - height, height, gfxTint(kSnow));
  }
}

// "До 2027: 09:33:59", the time left until midnight, in place of the city
// name: around row `mid`, in the larger of two fonts that fits.
void countdown(Language lang, const tm& now, int mid, uint16_t bg) {
  char text[40];
  const int left = newYearSecondsLeft(now);
  const int year = now.tm_year + 1901, h = left / 3600, m = left / 60 % 60, s = left % 60;
  if (lang == Language::En) USP_SNPRINTF(text, sizeof(text), "%d in %02d:%02d:%02d", year, h, m, s);
  else USP_SNPRINTF(text, sizeof(text), "До %d: %02d:%02d:%02d", year, h, m, s);
  const SmoothFont& font = smoothWidth(kSmoothText, text) <= kTitleRoom ? kSmoothText : kSmoothSmall;
  smoothCentered(font, text, mid - (font.inkTop + font.inkBottom) / 2, gfxTint(kGold), bg);
}

// The year in large digits and a greeting under it.
void greeting(Language lang, int year, uint16_t bg) {
  char text[32];
  USP_SNPRINTF(text, sizeof(text), "%d", year);
  smoothCentered(kSmoothHuge, text, 66, gfxTint(kDigits), bg);
  copyFlashLabel(text, lang == Language::Uk ? MINI_LABEL_LITERAL("З Новим роком!")
                     : lang == Language::Ru ? MINI_LABEL_LITERAL("С Новым годом!")
                                            : MINI_LABEL_LITERAL("Happy New Year!"));
  smoothCentered(kSmoothCity, text, 137, gfxTint(kGold), bg);
}

// The time under the greeting while the fireworks take the top rows.
void smallClock(const tm& now, uint16_t bg) {
  char text[12];
  USP_SNPRINTF(text, sizeof(text), "%02d:%02d:%02d", now.tm_hour, now.tm_min, now.tm_sec);
  smoothCentered(kSmoothText, text, 169, gfxTint(kDigits), bg);
}

// The time above the year, between the two trees.
void largeClock(const tm& now, uint16_t bg) {
  char text[8];
  USP_SNPRINTF(text, sizeof(text), "%02d:%02d", now.tm_hour, now.tm_min);
  smoothCentered(kSmoothBig, text, 27, gfxTint(kDigits), bg);
}

// One firework: 16 rays of the same length around (x, y), drawn between
// `from` and `to` points off the middle.
void firework(int x, int y, int from, int to, uint16_t color) {
  for (int dx = -2; dx <= 2; ++dx)
    for (int dy = -2; dy <= 2; ++dy) {
      const int ax = abs(dx), ay = abs(dy), smaller = ax < ay ? ax : ay;
      if (ax != 2 && ay != 2) continue;   // the 16 points on the edge of a 5 x 5 square
      // 256 divided by the distance of that point: straight, between, corner.
      const int scale = smaller == 0 ? 128 : smaller == 1 ? 114 : 90;
      gfxDev()->drawLine(x + dx * from * scale / 256, y + dy * from * scale / 256,
                         x + dx * to * scale / 256, y + dy * to * scale / 256, color);
    }
}

// Four fireworks. Each one grows for three seconds, then starts again.
void fireworks(int second, uint16_t bg) {
  gfxDev()->fillRect(4, kFireworksTop, 232, kFireworksHeight, bg);
  for (int i = 0; i < 4; ++i) {
    const int step = (second + i) % 3;
    const int y = i == 0 || i == 3 ? 52 : 46;
    // Another colour each time; an odd sum of both numbers gives the bright one.
    const int color = (second + i) / 3 + i;
    firework(30 + 60 * i, y, 2 + step * 4, 8 + step * 7, lightColor(color, color + 1));
  }
}
}  // namespace

/** Draw the parts that stay as they are. `part` is not NewYear::Off, `at`
 *  is the layout of the clock screen, `bg` its background, already filled. */
inline void drawNewYear(Language lang, NewYear part, const tm& now, const TimeLayout& at, uint16_t bg) {
  footerSnow();
  if (part != NewYear::Eve) greeting(lang, now.tm_year + 1900, bg);
  if (part == NewYear::Fireworks) return;
  const Fir fir = firFor(at);
  firTree(kFirX, fir);
  firTree(240 - kFirX, fir);
  if (part == NewYear::Eve) garlandWire(at.ruleY - kGarlandAboveRule);
}

/** Draw the parts that change every second: lights, countdown, fireworks. */
inline void drawNewYearSecond(Language lang, NewYear part, const tm& now, const TimeLayout& at,
                       uint16_t bg) {
  if (part == NewYear::Fireworks) {
    fireworks(now.tm_sec, bg);
    smallClock(now, bg);
    return;
  }
  const Fir fir = firFor(at);
  firLights(kFirX, fir, now.tm_sec);
  firLights(240 - kFirX, fir, now.tm_sec);
  if (part == NewYear::Day) {
    largeClock(now, bg);
    return;
  }
  garlandLights(at.ruleY - kGarlandAboveRule, now.tm_sec);
  countdown(lang, now, at.cityMid, bg);
}
}  // namespace uspmini
