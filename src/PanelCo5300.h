// PanelCo5300.h - the 2.16" 480 x 480 AMOLED with the CO5300 controller.
//
// The screens made for 240 x 240 points do not go to the glass: they are
// drawn into a small picture in memory, and MiniGlass.cpp enlarges it. The
// controller also takes only areas with an even start and an even size,
// which those screens do not keep to.
//
// Included by Gfx.cpp only, after the drawing library.
#pragma once
#include <esp_heap_caps.h>

/** The controller itself. The glass is mounted turned by a quarter. */
class GlassCo5300 final : public Arduino_CO5300 {
 public:
  GlassCo5300(Arduino_DataBus* bus, const bool& bgr)
      : Arduino_CO5300(bus, TFT_RST, 0, TFT_WIDTH + 2 * TFT_MARGIN, TFT_HEIGHT + 2 * TFT_MARGIN),
        bgr_(bgr) {}

  void setRotation(uint8_t r) override {
    // Bits of the 0x36 command: 0x80 rows from the bottom, 0x40 columns from
    // the right, 0x20 rows and columns swapped, 0x08 blue before red.
    static constexpr uint8_t kOrder[] = {0xA0, 0x00, 0x60, 0xC0};
    Arduino_TFT::setRotation(r);
    _bus->beginWrite();
    _bus->writeC8D8(CO5300_W_MADCTL, kOrder[_rotation & 3] | (bgr_ ? 0x08 : 0));
    _bus->endWrite();
  }

 private:
  const bool& bgr_;   // the colour order of the settings (Gfx.cpp)
};

/** The small picture, and the way to the glass. */
class PanelCo5300 final : public Arduino_GFX {
 public:
  PanelCo5300(Arduino_DataBus* bus, const bool& bgr)
      : Arduino_GFX(TFT_WIDTH, TFT_HEIGHT), glass_(bus, bgr) {}
  ~PanelCo5300() { free(small_); }

  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    small_ = static_cast<uint16_t*>(
        heap_caps_calloc(TFT_WIDTH * TFT_HEIGHT, sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    return small_ && glass_.begin(speed);
  }

  // ---- drawing in the small picture --------------------------------------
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

  // ---- the glass ----------------------------------------------------------
  void glassBegin(int x, int y, int w, int h) {
    glass_.startWrite();
    glass_.writeAddrWindow(x, y, w, h);
  }
  void glassRow(uint16_t* colors, int w) { glass_.writePixels(colors, w); }
  void glassEnd() { glass_.endWrite(); }
  void setLight(uint8_t level) { glass_.setBrightness(level); }
  /** The panel turns the picture itself: the small one stays as it is. */
  void setRotation(uint8_t r) override { glass_.setRotation(r); }
  void invertDisplay(bool on) override { glass_.invertDisplay(on); }

 private:
  GlassCo5300 glass_;
  uint16_t* small_ = nullptr;
  bool changed_ = false;
  int windowX_ = 0, windowY_ = 0, windowW_ = 1;
  uint32_t written_ = 0;   // points written since writeAddrWindow()
};
