#pragma once
// A picture of the whole screen in the external memory (PSRAM), for boards
// with a screen of more than 240 x 240 points (build flag USP_FRAME_CANVAS).
//
// A screen is drawn here from its background up, with smooth edges, and
// show() sends only the rows that changed since the last time. So a screen
// needs no code for its changed parts, and nothing flickers.
//
// Angles are in degrees: 0 at the top, 90 on the right. Colours are RGB565.
#include <Arduino.h>
#include <stdint.h>
#include <memory>
#include <utility>
#include "MiniSmoothFont.h"
#include "config.h"

class FrameCanvas {
 public:
  // The whole glass: the 240 x 240 screens stand in its middle.
  static constexpr int kWidth = TFT_WIDTH + 2 * TFT_MARGIN;
  static constexpr int kHeight = TFT_HEIGHT + 2 * TFT_MARGIN;
  static constexpr uint32_t kRetryMs = 60000;

  /** Take the memory for the picture, all of it or none. False when there
   *  is not enough: nothing may be drawn then, and it is tried again only
   *  after kRetryMs. Quick when the memory is already there. */
  bool begin();
  /** The points, row by row: a layer may keep and put back what it covers. */
  uint16_t* pixels() { return frame_.get(); }

  void clear(uint16_t color);
  /** A line of `width` points with round ends. */
  void line(float x0, float y0, float x1, float y1, float width, uint16_t color);
  void disc(float x, float y, float radius, uint16_t color) { line(x, y, x, y, 2 * radius, color); }
  /** A filled rectangle with round corners. */
  void card(int x, int y, int w, int h, int radius, uint16_t color);
  /** Part of a ring around the middle of the screen, from angle `from`
   *  clockwise to `to`. `outer` is the radius of its outer edge. */
  void ring(float outer, float width, float from, float to, uint16_t color);
  /** Text from `x`, with the middle of its digits on row `middle`.
   *  Returns the x after it. */
  int text(const SmoothFont& font, const char* text, int x, int middle, uint16_t color);

  /** Send the changed rows to the screen. */
  void show();
  /** Something else was drawn on the screen: send everything next time. */
  void forget() { sent_ = false; }

 private:
  struct Release {
    void operator()(uint16_t* memory) const;
  };
  using Pixels = std::unique_ptr<uint16_t[], Release>;
  void blend(int x, int y, uint16_t color, int level);
  void fill(int left, int y, int right, uint16_t color);   // part of a row
  template <typename Distance>
  void shape(int left, int top, int right, int bottom, uint16_t color, Distance distance);
  void sendRows(int y, int x, int width);

  Pixels frame_, shown_;   // the picture, and what the screen shows
  uint32_t failedAt_ = 0;  // millis() when there was no memory
  bool failed_ = false;
  bool sent_ = false;      // false: `shown_` is not what the screen shows
};
