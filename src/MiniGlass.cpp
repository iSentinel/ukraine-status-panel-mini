#include "MiniGlass.h"
#if USP_SQUARE_SCREEN
#include <Arduino.h>
#include <string.h>
#include "Gfx.h"
#include "MiniEnlarge.h"
#include "MiniPixelShift.h"

namespace uspmini {
namespace {
constexpr int kSize = FrameCanvas::kWidth;
static_assert(kSize == 480 && FrameCanvas::kHeight == kSize, "made for 480 x 480 points");
constexpr size_t kBytes = size_t(kSize) * kSize * sizeof(uint16_t);

GlassWindow s_window = nullptr;
uint16_t* s_below = nullptr;   // the screen without the window above it
bool s_smallOn = false;        // the enlarged picture is on the glass
uint32_t s_shownMinute = 0;    // when the glass got its last whole picture

uint32_t minuteNow() { return millis() / 60000; }

/** Move the picture. The points at the edge fill what gets free. */
void movePicture(uint16_t* points, PixelShift by) {
  const int first = by.y > 0 ? kSize - 1 : 0, step = by.y > 0 ? -1 : 1;
  for (int i = 0, y = first; i < kSize; ++i, y += step) {
    const int from = constrain(y - by.y, 0, kSize - 1);
    uint16_t* row = points + y * kSize;
    const uint16_t* source = points + from * kSize;
    const uint16_t left = source[0], right = source[kSize - 1];
    const int length = kSize - abs(by.x);
    memmove(row + (by.x > 0 ? by.x : 0), source + (by.x < 0 ? -by.x : 0), length * sizeof(uint16_t));
    for (int x = 0; x < by.x; ++x) row[x] = left;
    for (int x = length; x < kSize && by.x < 0; ++x) row[x] = right;
  }
}

/** Keep the screen, so the window can move without drawing it again. */
bool keepScreen() {
  if (!s_below) s_below = static_cast<uint16_t*>(malloc(kBytes));   // large: external memory
  if (s_below) memcpy(s_below, squareCanvas().pixels(), kBytes);
  return s_below;
}
}  // namespace

FrameCanvas& squareCanvas() {
  static FrameCanvas canvas;
  return canvas;
}

Picture squarePicture() { return {squareCanvas().pixels(), kSize, kSize}; }

void squareWindow(GlassWindow window) {
  if (window == s_window || !squareCanvas().begin()) return;
  if (!s_window && !keepScreen()) return;   // no memory: no window
  s_window = window;
  squareShowWindow();
}

bool squareMoveDue() { return minuteNow() != s_shownMinute; }

void squareShow() {
  s_smallOn = false;
  s_shownMinute = minuteNow();
  movePicture(squareCanvas().pixels(), pixelShift(s_shownMinute));
  if (s_window && keepScreen()) s_window(squareCanvas());
  squareCanvas().show();
}

void squareShowWindow() {
  if (!s_below) return;
  memcpy(squareCanvas().pixels(), s_below, kBytes);
  if (s_window) s_window(squareCanvas());
  squareCanvas().show();
}

void squareShowSmall() {
  FrameCanvas& canvas = squareCanvas();
  const uint16_t* small = gfxSmall();
  if (!small || !canvas.begin()) return;
  if (!gfxSmallChanged() && !(s_smallOn && squareMoveDue())) return;
  constexpr int kEdge = (kSize - kEnlargedSize) / 2;
  canvas.clear(small[0]);   // its background, or the frame of an alert
  enlarge(small, canvas.pixels() + kEdge * kSize + kEdge, kSize);
  squareShow();
  s_smallOn = true;
}
}  // namespace uspmini

void gfxShow() { uspmini::squareShowSmall(); }
#endif  // USP_SQUARE_SCREEN
