// PanelSmall.h - a picture of 240 x 240 points in memory instead of a panel.
//
// The boards with a larger glass draw the usual screens here. Another part
// then puts the picture on the glass in the size that fits: MiniGlass.cpp on
// the square glass, MiniStrip.cpp on the long one.
//
// Included by the panel headers only (PanelCo5300.h, PanelAxs15231b.h).
#pragma once
#include <esp_heap_caps.h>

class PanelSmall : public Arduino_GFX {
 public:
  PanelSmall() : Arduino_GFX(TFT_WIDTH, TFT_HEIGHT) {}
  ~PanelSmall() { free(small_); }

  /** Take the memory; false when there is none. */
  bool begin(int32_t = GFX_NOT_DEFINED) override {
    small_ = static_cast<uint16_t*>(
        heap_caps_calloc(TFT_WIDTH * TFT_HEIGHT, sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    return small_;
  }

  void writePixelPreclipped(int16_t x, int16_t y, uint16_t color) override {
    small_[y * TFT_WIDTH + x] = color;
    changed_ = true;
  }
  void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h,
                               uint16_t color) override {
    for (int row = y; row < y + h; ++row)
      for (int i = x; i < x + w; ++i) small_[row * TFT_WIDTH + i] = color;
    changed_ = true;
  }
  /** The next writePixels() fill this window, row by row. */
  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t) {
    windowX_ = x;
    windowY_ = y;
    windowW_ = w ? w : 1;
    written_ = 0;
  }
  void writePixels(uint16_t* colors, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i, ++written_)
      writePixel(windowX_ + int(written_ % windowW_), windowY_ + int(written_ / windowW_),
                 colors[i]);
  }
  const uint16_t* small() const { return small_; }
  /** True once after something was drawn in the small picture. */
  bool takeChanged() {
    const bool was = changed_;
    changed_ = false;
    return was;
  }

 private:
  uint16_t* small_ = nullptr;
  bool changed_ = false;
  int windowX_ = 0, windowY_ = 0, windowW_ = 1;
  uint32_t written_ = 0;   // points written since writeAddrWindow()
};
