// PanelAxs15231b.h - the long 3.49" LCD with the AXS15231B controller.
//
// The controller sees a glass of 172 x 640 points standing upright, cannot
// turn the picture, and takes only whole pictures from the top (over QSPI it
// has no command for the first row). So the whole picture is turned here.
// The usual 240 x 240 screens are drawn in memory (PanelSmall.h).
//
// Included by Gfx.cpp only, after the drawing library.
#pragma once
#include <Wire.h>
#include "PanelSmall.h"
#include "StripTurn.h"

/** The chip with more pins (TCA9554 on I2C). Its pins: 1 backlight, 5 reset
 *  of the screen (both only on the second version of the board), 6 keeps
 *  the battery on, 7 the speaker. */
class StripPins {
 public:
  /** Make the pins outputs: the power stays on, the screen is dark. */
  void begin() {
    Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL);
    write(kLevels, kPower);
    write(kInputs, uint8_t(~kUsed));
#if !USP_STRIP349_V1
    delay(30);
    write(kLevels, kPower & ~kReset);
    delay(250);
    write(kLevels, kPower);
    delay(30);
#endif
  }
  /** The screen has its first picture: the backlight may shine. */
  void lightOn() { write(kLevels, kPower | kLight); }

 private:
  static constexpr uint8_t kAddress = 0x20, kLevels = 1, kInputs = 3;   // registers
  static constexpr uint8_t kLight = 1 << 1, kReset = 1 << 5;
#if USP_STRIP349_V1
  static constexpr uint8_t kPower = 1 << 6 | 1 << 7, kUsed = kPower;
#else
  static constexpr uint8_t kPower = 1 << 6 | 1 << 7 | kReset, kUsed = kPower | kLight;
#endif

  static void write(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(kAddress);
    Wire.write(reg);
    Wire.write(value);
    if (Wire.endTransmission()) Serial.println(F("[boot] the board's pin chip does not answer"));
  }
};

/** The controller itself. */
class GlassAxs15231b final : public Arduino_AXS15231B {
 public:
  GlassAxs15231b(Arduino_DataBus* bus)
      : Arduino_AXS15231B(bus, TFT_RST, 0, false, GLASS_HEIGHT, GLASS_WIDTH, 0, 0, 0, 0,
                          kStart, sizeof(kStart)) {
    _override_datamode = SPI_MODE3;
  }
  /** The order of the colours; the picture itself is never turned here. */
  void setOrder(bool bgr) {
    _bus->beginWrite();
    _bus->writeC8D8(AXS15231B_MADCTL, bgr ? 0x08 : 0);
    _bus->endWrite();
  }

 private:
  // Wake up, 16 bits a point, switch on. The rest is set at the factory.
  static constexpr uint8_t kStart[] = {
      BEGIN_WRITE, WRITE_COMMAND_8, AXS15231B_SLPOUT, END_WRITE, DELAY, 100,
      BEGIN_WRITE, WRITE_C8_D8, AXS15231B_COLMOD, 0x55, WRITE_COMMAND_8, AXS15231B_DISPON, END_WRITE,
      DELAY, 100};
};

/** The small picture, and the way to the glass. */
class PanelAxs15231b final : public PanelSmall {
 public:
  PanelAxs15231b(Arduino_DataBus* bus, const bool& bgr) : glass_(bus), bgr_(bgr) {}

  bool begin(int32_t = GFX_NOT_DEFINED) override {
    constexpr int32_t kSpeed = 40000000;   // as in the maker's examples
    pins_.begin();
    return PanelSmall::begin() && glass_.begin(kSpeed);
  }

  /** Send the whole glass: GLASS_WIDTH x GLASS_HEIGHT points, row by row. */
  void showPicture(const uint16_t* picture) {
    glass_.startWrite();
    glass_.writeAddrWindow(0, 0, GLASS_HEIGHT, GLASS_WIDTH);
    for (int row = 0; row < GLASS_WIDTH; row += kRows) {
      uspmini::turnStrip(picture, GLASS_WIDTH, GLASS_HEIGHT, row, kRows, over_, block_);
      glass_.writePixels(block_, kRows * GLASS_HEIGHT);
    }
    glass_.endWrite();
    if (!lit_) pins_.lightOn();
    lit_ = true;
  }
  /** Only as it is or upside down: there is no room for the quarters. */
  void setRotation(uint8_t r) override {
    over_ = r & 2;
    glass_.setOrder(bgr_);
  }
  void invertDisplay(bool on) override { glass_.invertDisplay(on); }

 private:
  static constexpr int kRows = 16;   // rows of the controller sent together
  StripPins pins_;
  GlassAxs15231b glass_;
  const bool& bgr_;     // the colour order of the settings (Gfx.cpp)
  bool over_ = false;   // upside down
  bool lit_ = false;
  uint16_t block_[kRows * GLASS_HEIGHT];
};
