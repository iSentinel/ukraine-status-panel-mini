#include "MiniSquareParts.h"
#if USP_SMALL_PICTURE
#include <math.h>
#include <string.h>
#include "Gfx.h"
#include "MiniFont.h"   // nextGlyph()
#include "MiniOutlineFont.h"
#include "MiniSmoothColor.h"
#include "MiniThreat.h"

namespace uspmini {
namespace {
// The signs as closed lines: x to the right, y up, 32 units high, with the
// middle at 0. A letter of MiniOutline.h, one for each Sign.
constexpr int16_t kSignPoints[][2] = {
    {-5, 15}, {5, 15}, {5, 0}, {12, 0}, {0, -15}, {-12, 0}, {-5, 0},              // a thick arrow
    {0, 15}, {4, 9}, {4, -6}, {10, -13}, {3, -10}, {-3, -10}, {-10, -13}, {-4, -6}, {-4, 9},   // fins
    {-6, 15}, {0, 10}, {6, 15}, {4, 7}, {8, 1}, {8, -7}, {4, -13}, {0, -15}, {-4, -13},
    {-8, -7}, {-8, 1}, {-4, 7},                                                    // a tail above
    {-13, -13}, {-13, 13}, {-7, 13}, {0, 3}, {7, 13}, {13, 13}, {13, -13}, {7, -13}, {7, 3},
    {0, -7}, {-7, 3}, {-7, -13},                                                   // the letter M
    {0, 13}, {13, -11}, {0, -5}, {-13, -11},                                       // a wide wing
    {-8, 6}, {-8, 11}, {-4, 15}, {4, 15}, {9, 10}, {9, 4}, {3, -2}, {3, -6}, {-3, -6}, {-3, 0},
    {3, 6}, {3, 9}, {-2, 10}, {-3, 6},                                             // a question
    {-3, -10}, {3, -10}, {3, -15}, {-3, -15},                                      // ... and its dot
    {3, 16}, {-10, -3}, {-1, -3}, {-3, -16}, {10, 4}, {1, 4},                      // a bolt
};
constexpr uint16_t kSignEnds[] = {7, 16, 28, 40, 44, 58, 62, 68};
constexpr OutlineLetter kSignLetters[] = {{'0', 0, 0, 1}, {'1', 0, 1, 1}, {'2', 0, 2, 1},
                                          {'3', 0, 3, 1}, {'4', 0, 4, 1}, {'5', 0, 5, 2},
                                          {'6', 0, 7, 1}};
constexpr OutlineFont kSigns = {kSignPoints, kSignEnds, kSignLetters, 7, 32, 0, 0};
constexpr uint16_t kThreatInks[kThreatKinds] = {0xE51F, 0xFC0C, 0xFFFF, 0xFFFF, 0xFFE0, 0xFFFF};

Picture pictureOf(FrameCanvas& canvas) {
  return {canvas.pixels(), FrameCanvas::kWidth, FrameCanvas::kHeight};
}

/** Copy the beginning of `text` that has room for "..." after it. */
void cutText(const char* text, float size, float room, char (&out)[96]) {
  room -= outlineWidth(kOutlineText, "...", size);
  size_t used = 0;
  for (const char* next = text; *next;) {
    nextGlyph(next);
    const size_t length = size_t(next - text);
    if (length + 4 > sizeof(out)) break;
    memcpy(out, text, length);
    out[length] = 0;
    if (outlineWidth(kOutlineText, out, size) > room) break;
    used = length;
  }
  memcpy(out + used, "...", 4);
}
}  // namespace

float squareText(FrameCanvas& canvas, int x, int y, const SquareText& text) {
  if (!text.text[0]) return 0;
  const char* shown = text.text;
  char cut[96];
  float size = text.size, width = outlineWidth(kOutlineText, shown, size);
  if (width > text.room) {
    size = fmaxf(size * text.room / width, fminf(kSmallestText, size));
    if (outlineWidth(kOutlineText, shown, size) > text.room + 1) {
      cutText(text.text, size, text.room, cut);
      shown = cut;
    }
    width = outlineWidth(kOutlineText, shown, size);
  }
  const float left = text.side == Side::Left ? x : text.side == Side::Right ? x - width : x - width / 2;
  outlineText(pictureOf(canvas), kOutlineText, shown, left, y, size, text.color);
  return width;
}

void squareSign(FrameCanvas& canvas, Sign sign, float x, float y, float size, uint16_t color) {
  const char letter[2] = {char('0' + int(sign)), 0};
  outlineText(pictureOf(canvas), kSigns, letter, x, y, size, color);
}

void squareThreat(FrameCanvas& canvas, uint8_t kind, float x, float y, float size) {
  const int rank = threatRank(kind), half = int(size / 2);
  canvas.card(int(x) - half, int(y) - half, 2 * half, 2 * half, int(size / 5), 0);
  squareSign(canvas, Sign(rank), x, y, size * .72f, gfxTint(kThreatInks[rank]));
}

void squareWifi(FrameCanvas& canvas, int x, int y, uint16_t color) {
  // Three bows, each a quarter of a circle made of short lines.
  constexpr int kParts = 6;
  constexpr float kQuarter = 1.5708f;
  for (int r = 20; r > 5; r -= 7)
    for (int part = 0; part < kParts; ++part) {
      const float a = kQuarter * (float(part) / kParts - .5f), b = a + kQuarter / kParts;
      canvas.line(x + r * sinf(a), y + 9 - r * cosf(a), x + r * sinf(b), y + 9 - r * cosf(b), 3.6f, color);
    }
  canvas.disc(x, y + 8, 3, color);
}

void squareClockSign(FrameCanvas& canvas, int x, int y, int radius, uint16_t color, uint16_t back) {
  canvas.disc(x, y, radius, color);
  canvas.disc(x, y, radius - 4, back);
  canvas.line(x, y - radius * .55f, x, y, 3.5f, color);
  canvas.line(x, y, x + radius * .42f, y + radius * .2f, 3.5f, color);
}

void squareBattery(FrameCanvas& canvas, int x, int y, const BatteryLook& battery, uint16_t muted,
                   uint16_t back) {
  if (!battery.shown) return;
  const uint16_t charge = battery.percent <= 15 && !battery.external ? C_RED
      : battery.external ? gfxTint(0x2DE7) : gfxTint(0xFC60);
  canvas.card(x, y - 10, 36, 20, 5, muted);
  canvas.card(x + 2, y - 8, 32, 16, 3, back);
  canvas.card(x + 37, y - 4, 4, 8, 1, muted);
  const int width = 28 * battery.percent / 100;
  if (width > 1) canvas.card(x + 4, y - 6, width, 12, width > 4 ? 2 : 0, charge);
}

uint16_t squareMix(uint16_t color, uint16_t back, unsigned part) { return smoothMix(color, back, part); }

uint16_t readableOn(uint16_t back) {
  const int light = (back >> 11) * 2 * 3 + (back >> 5 & 63) * 6 + (back & 31) * 2;   // of 630
  return light > 330 ? 0x0000 : 0xFFFF;
}
}  // namespace uspmini
#endif  // USP_SMALL_PICTURE
