#include "FrameCanvas.h"
#if USP_FRAME_CANVAS
#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>
#include "Gfx.h"
#include "MiniSmoothColor.h"
#include "MiniSmoothFit.h"
#include "MiniSmoothRows.h"

using namespace uspmini;

namespace {
constexpr size_t kBytes = size_t(FrameCanvas::kWidth) * FrameCanvas::kHeight * sizeof(uint16_t);
constexpr int kFull = 15;       // the level of a point inside a shape
constexpr float kDegree = 3.14159265f / 180;

#if !USP_STRIP_SCREEN
constexpr int kBandRows = 2;    // rows sent together; some panels need pairs

// Where the rows go: straight to the panel, or past the small picture that
// takes the 240 x 240 screens (Gfx.h).
#if USP_SQUARE_SCREEN
void glassBegin(int x, int y, int width) { gfxGlassBegin(x, y, width, kBandRows); }
void glassRow(uint16_t* row, int width) { gfxGlassRow(row, width); }
void glassEnd() { gfxGlassEnd(); }
#else
void glassBegin(int x, int y, int width) {
  gfxWindowBegin(x - TFT_MARGIN, y - TFT_MARGIN, width, kBandRows);
}
void glassRow(uint16_t* row, int width) { gfxWindowRow(row, width); }
void glassEnd() { gfxWindowEnd(); }
#endif
#endif  // !USP_STRIP_SCREEN

// Never from the small internal memory: the network needs it.
uint16_t* takeMemory() {
  return static_cast<uint16_t*>(heap_caps_malloc(kBytes, MALLOC_CAP_SPIRAM));
}

/** Level 0..15 of a point `distance` points outside the edge of a shape. */
int levelAt(float distance) {
  const float level = (0.5f - distance) * kFull + 0.5f;
  return level <= 0 ? 0 : level >= kFull ? kFull : int(level);
}

/** Half the width of a circle of `radius`, `dy` rows from its middle. */
int halfWidth(float radius, float dy) {
  const float square = radius * radius - dy * dy;
  return square > 0 ? int(sqrtf(square)) : -1;
}

/** Row of the middle of the digits in a line of `font`. */
int digitMiddle(const SmoothFont& font) {
  SmoothGlyph digit;
  return findSmooth(font, '0', digit) ? digit.dy + digit.h / 2 : font.lineHeight / 2;
}
}  // namespace

void FrameCanvas::Release::operator()(uint16_t* memory) const { heap_caps_free(memory); }

bool FrameCanvas::begin() {
  if (frame_) return true;
  if (failed_ && uint32_t(millis() - failedAt_) < kRetryMs) return false;
  Pixels frame(takeMemory());
  Pixels shown(frame ? takeMemory() : nullptr);
  failed_ = !shown;
  if (failed_) {   // the first block, if any, is given back here
    failedAt_ = millis();
    return false;
  }
  frame_ = std::move(frame);
  shown_ = std::move(shown);
  return true;
}

void FrameCanvas::clear(uint16_t color) {
  for (int i = 0; i < kWidth * kHeight; ++i) frame_[i] = color;
}

void FrameCanvas::blend(int x, int y, uint16_t color, int level) {
  if (level <= 0 || x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
  uint16_t& point = frame_[y * kWidth + x];
  point = level >= kFull ? color : smoothMix(color, point, level);
}

// Colour every point of the box by its distance from the edge of the shape
// (below 0: inside).
template <typename Distance>
void FrameCanvas::shape(int left, int top, int right, int bottom, uint16_t color,
                        Distance distance) {
  for (int y = top; y <= bottom; ++y)
    for (int x = left; x <= right; ++x) blend(x, y, color, levelAt(distance(x, y)));
}

void FrameCanvas::line(float x0, float y0, float x1, float y1, float width, uint16_t color) {
  const float dx = x1 - x0, dy = y1 - y0, square = dx * dx + dy * dy, half = width / 2;
  const int room = int(half) + 2;
  shape(int(fminf(x0, x1)) - room, int(fminf(y0, y1)) - room, int(fmaxf(x0, x1)) + room,
        int(fmaxf(y0, y1)) + room, color, [&](int x, int y) {
          // The nearest place on the line: 0 is its start, 1 its end.
          const float along = square > 0 ? ((x - x0) * dx + (y - y0) * dy) / square : 0;
          const float at = fminf(fmaxf(along, 0), 1);
          return hypotf(x - x0 - at * dx, y - y0 - at * dy) - half;
        });
}

// Only the corners need the distance; everything else is a plain fill.
void FrameCanvas::card(int x, int y, int w, int h, int radius, uint16_t color) {
  if (w <= 0 || h <= 0) return;
  const int corner = radius < 1 ? 0 : radius + 1, last = x + w - 1;
  const float middleX = x + (w - 1) / 2.0f, middleY = y + (h - 1) / 2.0f;
  const auto distance = [&](int px, int py) {
    // How far the point is beyond the straight part of each side.
    const float outX = fabsf(px - middleX) - (w / 2.0f - radius);
    const float outY = fabsf(py - middleY) - (h / 2.0f - radius);
    return hypotf(fmaxf(outX, 0), fmaxf(outY, 0)) + fminf(fmaxf(outX, outY), 0) - radius;
  };
  for (int row = y; row < y + h; ++row) {
    const bool round = row < y + corner || row >= y + h - corner;
    const int side = round ? (corner < w / 2 ? corner : w / 2) : 0;
    shape(x, row, x + side - 1, row, color, distance);
    fill(x + side, row, last - side, color);
    shape(last - side + 1, row, last, row, color, distance);
  }
}

void FrameCanvas::fill(int left, int y, int right, uint16_t color) {
  if (y < 0 || y >= kHeight) return;
  if (left < 0) left = 0;
  if (right >= kWidth) right = kWidth - 1;
  for (uint16_t* point = &frame_[y * kWidth + left]; left <= right; ++left) *point++ = color;
}

void FrameCanvas::ring(float outer, float width, float from, float to, uint16_t color) {
  const float middleX = (kWidth - 1) / 2.0f, middleY = (kHeight - 1) / 2.0f;
  const float sweep = to - from, line = outer - width / 2;
  if (sweep <= 0) return;
  const float startX = sinf(from * kDegree), startY = -cosf(from * kDegree);
  const float endX = sinf(to * kDegree), endY = -cosf(to * kDegree);
  const auto distance = [&](int px, int py) {
    const float x = px - middleX, y = py - middleY;
    const float edge = fabsf(hypotf(x, y) - line) - width / 2;
    if (sweep >= 360) return edge;
    // Beyond the first and beyond the last side of the part, in points.
    const float before = startY * x - startX * y, after = endX * y - endY * x;
    return fmaxf(edge, sweep <= 180 ? fmaxf(before, after) : fminf(before, after));
  };
  for (int y = 0; y < kHeight; ++y) {
    const int wide = halfWidth(outer + 1, y - middleY);
    if (wide < 0) continue;
    // The empty middle of the row is not looked at.
    const int hole = halfWidth(outer - width - 2, y - middleY);
    const int left = int(middleX) - wide, right = int(middleX) + 1 + wide;
    if (hole < 1) {
      shape(left, y, right, y, color, distance);
      continue;
    }
    shape(left, y, int(middleX) - hole + 1, y, color, distance);
    shape(int(middleX) + hole, y, right, y, color, distance);
  }
}

int FrameCanvas::text(const SmoothFont& font, const char* text, int x, int middle,
                      uint16_t color) {
  // The font rows come as levels instead of colours, so the letters stand on
  // whatever is already drawn.
  static const uint16_t levels[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
  const int top = middle - digitMiddle(font);
  SmoothGlyph g;
  while (*text) {
    const uint16_t code = nextGlyph(text);
    if (!findSmooth(font, code, g) && !findSmooth(font, ' ', g)) continue;
    int point = 0;
    smoothRows(font, g, levels, [&](const uint16_t* row, int count) {
      for (int i = 0; i < count; ++i, ++point)
        blend(x + point % g.advance, top + font.inkTop + point / g.advance, color, row[i]);
    });
    x += g.advance;
  }
  return x;
}

#if USP_STRIP_SCREEN
// This panel takes only whole pictures.
void FrameCanvas::show() {
  if (sent_ && !memcmp(frame_.get(), shown_.get(), kBytes)) return;
  memcpy(shown_.get(), frame_.get(), kBytes);
  gfxGlassPicture(frame_.get());
  sent_ = true;
}
#else
void FrameCanvas::show() {
  for (int y = 0; y < kHeight; y += kBandRows) {
    int first = kWidth, last = -1;
    for (int row = y; row < y + kBandRows; ++row) {
      const uint16_t *now = &frame_[row * kWidth], *was = &shown_[row * kWidth];
      if (!sent_) first = 0, last = kWidth - 1;
      else if (memcmp(now, was, kWidth * sizeof(uint16_t))) {
        int left = 0, right = kWidth - 1;
        while (now[left] == was[left]) ++left;
        while (now[right] == was[right]) --right;
        if (left < first) first = left;
        if (right > last) last = right;
      }
    }
    // An even start and an even width: some panels take nothing else.
    first &= ~1;
    if (last >= 0) sendRows(y, first, (last | 1) - first + 1);
  }
  sent_ = true;
}

// Send `width` points from `x` of the band that starts at row `y`.
void FrameCanvas::sendRows(int y, int x, int width) {
  uint16_t row[kWidth];   // the display library may change what it sends
  glassBegin(x, y, width);
  for (int i = y; i < y + kBandRows; ++i) {
    const uint16_t* from = &frame_[i * kWidth + x];
    memcpy(row, from, width * sizeof(uint16_t));
    memcpy(&shown_[i * kWidth + x], from, width * sizeof(uint16_t));
    glassRow(row, width);
  }
  glassEnd();
}
#endif  // USP_STRIP_SCREEN
#endif  // USP_FRAME_CANVAS
