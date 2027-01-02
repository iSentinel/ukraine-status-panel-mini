#pragma once
// Host-only stand-in for the panel library (GFX Library for Arduino 1.6.9),
// for the screen picture test (tests/test_screens.py). The real screen code
// (src/Gfx.cpp, src/MiniMode.cpp and the font files) draws into a picture
// kept in memory instead of the panel: 240 x 240 points, RGB565 colours.
// With TFT_MARGIN the glass has that many more points on each side.
// Never on target include paths.
//
// The same as on the panel:
// - points, rectangles and lines along the screen;
// - text in the classic font (classic_font.h): size, colour, background,
//   cursor and wrapping at the right edge;
// - window writes (writeAddrWindow and writePixels) of the smooth fonts.
// Simpler than on the panel, so single points at the edge may differ:
// - circles, rounded corners, slanted lines and triangles.
// Not in the picture at all:
// - rotation, colour order and inversion: the panel does them itself, so
//   the picture is the one the firmware draws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "classic_font.h"

// As in src/config.h: these screens are drawn in memory first.
#ifndef USP_SMALL_PICTURE
#define USP_SMALL_PICTURE (USP_SQUARE_SCREEN || USP_STRIP_SCREEN)
#endif

#define GFX_NOT_DEFINED -1
// Panel commands that src/Gfx.cpp sends for the rotation and colour order.
#define ST7789_MADCTL 0x36
#define ST7789_MADCTL_MY 0x80
#define ST7789_MADCTL_MX 0x40
#define ST7789_MADCTL_MV 0x20

/** The wires to the panel. Commands sent over them are not kept. */
class Arduino_DataBus {
 public:
  virtual ~Arduino_DataBus() = default;
  void beginWrite() {}
  void endWrite() {}
  void writeC8D8(uint8_t, uint8_t) {}
};

/** The hardware SPI bus (data/command pin and chip select pin). */
class Arduino_HWSPI : public Arduino_DataBus {
 public:
  explicit Arduino_HWSPI(int8_t, int8_t = GFX_NOT_DEFINED) {}
};

/** Drawing on the 240 x 240 picture. */
class Arduino_GFX {
 public:
#ifdef TFT_MARGIN
  static constexpr int kMargin = TFT_MARGIN;   // a larger glass, see src/config.h
#else
  static constexpr int kMargin = 0;
#endif
  static constexpr int kScreen = 240;   // the usual screens, in the middle of the glass
#ifdef GLASS_WIDTH
  static constexpr int kWidth = GLASS_WIDTH;
  static constexpr int kHeight = GLASS_HEIGHT;
#else
  static constexpr int kWidth = kScreen + 2 * kMargin;
  static constexpr int kHeight = kWidth;
#endif
  /** The picture: RGB565 colours, row by row from the top left corner. */
  uint16_t pixels[kWidth * kHeight] = {};
#if USP_STRIP_SCREEN
  // The part of src/PanelAxs15231b.h that src/Gfx.cpp uses.
  void showPicture(const uint16_t* picture) { std::copy(picture, picture + kWidth * kHeight, pixels); }
#endif
#if USP_SMALL_PICTURE
  // The parts of src/PanelSmall.h and src/PanelCo5300.h that src/Gfx.cpp uses.
  const uint16_t* small() const { return small_; }
  bool takeChanged() { return std::exchange(changed_, false); }
  void glassBegin(int x, int y, int w, int) { glassX_ = x; glassY_ = y; glassW_ = w; }
  /** The next `w` points of the glass; a row of the window at a time. */
  void glassRow(const uint16_t* colors, int w) {
    for (int i = 0; i < w; ++i) pixels[glassY_ * kWidth + glassX_ + i] = colors[i];
    ++glassY_;
  }
  void glassEnd() {}
#endif
  unsigned smoothWindows = 0;  // one window per smooth glyph
  unsigned outside = 0;        // points drawn outside the screen

  /** Begin to count the points that blink (see blinked()). */
  void watch() {
    std::copy(std::begin(pixels), std::end(pixels), before_);
    std::fill(std::begin(blinked_), std::end(blinked_), false);
  }
  /** How many points blinked since watch(): they had for a moment a colour
   *  that is neither their old one nor the one they have now. */
  int blinked() const { return int(std::count(std::begin(blinked_), std::end(blinked_), true)); }

  virtual ~Arduino_GFX() = default;
  virtual void setRotation(uint8_t r) { _rotation = r & 3; }
  void invertDisplay(bool) {}

  // ---- points, rectangles and lines -------------------------------------
  /** One point; points outside the screen are left out, as on the panel. */
  void writePixel(int x, int y, uint16_t c) {
#if USP_SMALL_PICTURE
    // The firmware draws these screens in memory and enlarges them.
    if (x >= 0 && y >= 0 && x < kScreen && y < kScreen) small_[y * kScreen + x] = c;
    else ++outside;
    changed_ = true;
    return;
#endif
    x += kMargin;
    y += kMargin;
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) {
      ++outside;
      return;
    }
    const int at = y * kWidth + x;
    // Another colour over one that had already changed: that one was only
    // seen for a moment.
    if (pixels[at] != before_[at] && c != pixels[at]) blinked_[at] = true;
    pixels[at] = c;
  }
  void drawPixel(int x, int y, uint16_t c) { writePixel(x, y, c); }
  /** A filled w x h rectangle; nothing when w or h is 0 or less. */
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i) writePixel(x + i, y + j, c);
  }
#if USP_SMALL_PICTURE
  void fillScreen(uint16_t c) { fillRect(0, 0, kScreen, kScreen, c); }
#else
  void fillScreen(uint16_t c) { fillRect(-kMargin, -kMargin, kWidth, kHeight, c); }
#endif
  void drawFastHLine(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  /** The outline of a w x h rectangle, one point wide. */
  void drawRect(int x, int y, int w, int h, uint16_t c) {
    drawFastHLine(x, y, w, c);
    drawFastHLine(x, y + h - 1, w, c);
    drawFastVLine(x, y, h, c);
    drawFastVLine(x + w - 1, y, h, c);
  }
  /** A straight line, both ends included (Bresenham's steps). */
  void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
      writePixel(x0, y0, c);
      if (x0 == x1 && y0 == y1) return;
      const int twice = 2 * err;
      if (twice >= dy) { err += dy; x0 += sx; }   // step along x
      if (twice <= dx) { err += dx; y0 += sy; }   // step along y
    }
  }

  // ---- round shapes and triangles (simple rules, see the top) -----------
  /** A ring of radius r, one point wide, around (x0, y0). */
  void drawCircle(int x0, int y0, int r, uint16_t c) {
    for (int j = -r; j <= r; ++j)
      for (int i = -r; i <= r; ++i)
        if (inCircle(i, j, r) && !inCircle(i, j, r - 1)) writePixel(x0 + i, y0 + j, c);
  }
  /** A filled circle of radius r around (x0, y0). */
  void fillCircle(int x0, int y0, int r, uint16_t c) {
    for (int j = -r; j <= r; ++j)
      for (int i = -r; i <= r; ++i)
        if (inCircle(i, j, r)) writePixel(x0 + i, y0 + j, c);
  }
  /** A filled w x h rectangle with its corners rounded to radius r. */
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    r = std::min(r, std::min(w, h) / 2);   // as the panel library does
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i) {
        // Distance to the nearest point of the inner rectangle, which lies
        // r points in from each edge.
        const int di = i < r ? i - r : (i > w - r - 1 ? i - (w - r - 1) : 0);
        const int dj = j < r ? j - r : (j > h - r - 1 ? j - (h - r - 1) : 0);
        if (inCircle(di, dj, r)) writePixel(x + i, y + j, c);
      }
  }
  /** A filled triangle: the points inside it or on its sides. */
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    for (int y = std::min({y0, y1, y2}); y <= std::max({y0, y1, y2}); ++y)
      for (int x = std::min({x0, x1, x2}); x <= std::max({x0, x1, x2}); ++x) {
        const long a = side(x0, y0, x1, y1, x, y), b = side(x1, y1, x2, y2, x, y);
        const long d = side(x2, y2, x0, y0, x, y);
        if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) writePixel(x, y, c);
      }
  }

  // ---- text in the classic font -----------------------------------------
  void setTextWrap(bool on) { wrap_ = on; }
  void setTextSize(uint8_t size) { textSize_ = size ? size : 1; }
  /** Letters only: the background between them is left as it is. */
  void setTextColor(uint16_t c) { textColor_ = textBg_ = c; }
  /** Letters on a background of colour `bg`. */
  void setTextColor(uint16_t c, uint16_t bg) { textColor_ = c; textBg_ = bg; }
  void setCursor(int x, int y) { cursorX_ = x; cursorY_ = y; }
  /** Write `text` at the cursor and move the cursor on. */
  void print(const char* text) {
    for (; *text; ++text) write(uint8_t(*text));
  }
  /** One letter: 6 x 8 points times the text size, from the top left corner. */
  void drawChar(int x, int y, unsigned char ch, uint16_t c, uint16_t bg) {
    const uint8_t* columns = letter(ch);
    for (int i = 0; i < 6; ++i)
      for (int j = 0; j < 8; ++j) {
        const bool ink = i < 5 && (columns[i] >> j & 1);   // 6th column: always empty
        if (ink || bg != c)
          fillRect(x + i * textSize_, y + j * textSize_, textSize_, textSize_, ink ? c : bg);
      }
  }

 protected:
  uint8_t _rotation = 0;

 private:
  uint16_t before_[kWidth * kHeight] = {};   // the picture at watch()
  bool blinked_[kWidth * kHeight] = {};
  /** A point (i, j) away from the centre is inside a circle of radius r when
   *  it is less than r + 1/2 away: i*i + j*j <= r*r + r in whole numbers. */
  static bool inCircle(int i, int j, int r) { return i * i + j * j <= r * r + r; }
  /** Which side of the line from (ax, ay) to (bx, by) the point (x, y) is
   *  on: above 0 one side, below 0 the other, 0 on the line. */
  static long side(int ax, int ay, int bx, int by, int x, int y) {
    return long(bx - ax) * (y - ay) - long(by - ay) * (x - ax);
  }
  /** The five columns of the letter `ch` in the classic font. */
  static const uint8_t* letter(unsigned char ch) {
    if (ch == kClassicUpArrow || ch == kClassicDownArrow)
      return &kClassicArrows[(ch - kClassicUpArrow) * 5];
    if (ch < kClassicFirst || ch > kClassicLast) {
      // The table has only what the firmware draws: stop the test here
      // instead of drawing a made-up letter.
      std::fprintf(stderr, "stand-in panel: no letter for code %d\n", ch);
      std::exit(2);
    }
    return &kClassicFont[(ch - kClassicFirst) * 5];
  }
  /** One character of print(): a new line, or a letter at the cursor. */
  void write(uint8_t ch) {
    if (ch == '\r') return;
    if (ch == '\n' || (wrap_ && cursorX_ + textSize_ * 6 > kScreen)) {
      cursorX_ = 0;   // a new line: '\n', or no room left with wrapping on
      cursorY_ += textSize_ * 8;
      if (ch == '\n') return;
    }
    drawChar(cursorX_, cursorY_, ch, textColor_, textBg_);
    cursorX_ += textSize_ * 6;
  }
  bool wrap_ = true;   // the panel library starts with wrapping on
  int textSize_ = 1;
  uint16_t textColor_ = 0xFFFF, textBg_ = 0xFFFF;
  int cursorX_ = 0, cursorY_ = 0;
#if USP_SMALL_PICTURE
  uint16_t small_[kScreen * kScreen] = {};
  bool changed_ = false;
  int glassX_ = 0, glassY_ = 0, glassW_ = 0;
#endif
};

/** A panel driven over SPI: adds the start and the window writes. */
class Arduino_TFT : public Arduino_GFX {
 public:
  explicit Arduino_TFT(Arduino_DataBus* bus) : _bus(bus) {}
  /** Start the panel; it always starts here. */
  virtual bool begin(int32_t = GFX_NOT_DEFINED) { return true; }
  void startWrite() {}
  void endWrite() {}
  /** The next writePixels() fill this w x h window, row by row. */
  void writeAddrWindow(int x, int y, int w, int) {
    ++smoothWindows;
    windowX_ = x;
    windowY_ = y;
    windowW_ = std::max(w, 1);
    written_ = 0;
  }
  /** The next `count` points of the window, left to right. */
  void writePixels(uint16_t* colours, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i, ++written_)
      writePixel(windowX_ + int(written_ % windowW_), windowY_ + int(written_ / windowW_),
                 colours[i]);
  }

 protected:
  Arduino_DataBus* _bus;
  int8_t _override_datamode = GFX_NOT_DEFINED;   // SPI mode asked by src/Gfx.cpp

 private:
  int windowX_ = 0, windowY_ = 0, windowW_ = 1;
  uint32_t written_ = 0;   // points written since writeAddrWindow()
};

/** The ST7789 panel of the SmallTV. Its sizes and offsets are not needed. */
class Arduino_ST7789 : public Arduino_TFT {
 public:
  Arduino_ST7789(Arduino_DataBus* bus, int8_t = GFX_NOT_DEFINED, uint8_t = 0, bool = false,
                 int16_t = 240, int16_t = 320, uint8_t = 0, uint8_t = 0, uint8_t = 0,
                 uint8_t = 0)
      : Arduino_TFT(bus) {}
};
