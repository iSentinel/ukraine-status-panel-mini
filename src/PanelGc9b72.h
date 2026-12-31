// PanelGc9b72.h — the round 2.1" 360x360 screen with the GC9B72 controller.
//
// The start sequence below is from Arduino_GC9B72,
// github.com/MaliosDark/Arduino_GC9B72, which took it from the xboot project.
// Copyright (c) 2026 MaliosDark. MIT License, text in
// src/LICENSE-ARDUINO-GC9B72.
//
// Included by Gfx.cpp only, after the drawing library.
#pragma once

static const uint8_t kGc9b72Init[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEF,
    WRITE_C8_D8, 0x80, 0x19,
    WRITE_C8_D8, 0x82, 0x09,
    WRITE_C8_D8, 0x83, 0x03,
    WRITE_C8_D8, 0x88, 0x00,
    WRITE_C8_D8, 0x89, 0x38,
    WRITE_C8_D8, 0x8A, 0x40,
    WRITE_C8_D8, 0x8B, 0x0A,
    WRITE_C8_D8, 0x8C, 0x00,
    WRITE_C8_D8, 0x81, 0xFF,
    WRITE_C8_D8, 0x84, 0xFF,
    WRITE_C8_D8, 0x85, 0xFF,
    WRITE_C8_D8, 0x86, 0xFF,
    WRITE_C8_D8, 0x87, 0xFF,
    WRITE_C8_D8, 0x8E, 0xFF,
    WRITE_C8_D8, 0x8F, 0xFF,
    WRITE_C8_D8, 0x98, 0x3E,
    WRITE_C8_D8, 0x99, 0x3E,
    WRITE_C8_D8, 0x7D, 0x72,

    WRITE_COMMAND_8, 0x70,
    WRITE_BYTES, 10, 0x02, 0x03, 0x03, 0x06, 0x03, 0x03, 0x09, 0x07, 0x09, 0x03,

    WRITE_COMMAND_8, 0x90,
    WRITE_BYTES, 4, 0x06, 0x06, 0x01, 0x01,

    WRITE_COMMAND_8, 0x93,
    WRITE_BYTES, 3, 0x02, 0xFF, 0x00,

    WRITE_C8_D8, 0xCB, 0x02,

    WRITE_COMMAND_8, 0xFB,
    WRITE_BYTES, 2, 0x00, 0x00,

    WRITE_C8_D8, 0xF6, 0xC0,

    WRITE_COMMAND_8, 0x6C,
    WRITE_BYTES, 7, 0x00, 0x00, 0x22, 0x00, 0xCC, 0x04, 0x58,

    WRITE_COMMAND_8, 0xAA,
    WRITE_BYTES, 2, 0x0B, 0x00,

    WRITE_C8_D8, 0xEC, 0x07,
    WRITE_C8_D8, 0xF9, 0x40,

    WRITE_COMMAND_8, 0xEB,
    WRITE_BYTES, 2, 0x01, 0x67,

    WRITE_COMMAND_8, 0x74,
    WRITE_BYTES, 6, 0x01, 0x60, 0x00, 0x00, 0x00, 0x00,

    WRITE_COMMAND_8, 0xB5,
    WRITE_BYTES, 3, 0x14, 0x14, 0x14,

    WRITE_COMMAND_8, 0x6E,
    WRITE_BYTES, 32,
    0x0B, 0x0B, 0x09, 0x09, 0x13, 0x13, 0x11, 0x11,
    0x16, 0x15, 0x01, 0x04, 0x00, 0x0D, 0x1D, 0x00,
    0x00, 0x1D, 0x0D, 0x00, 0x04, 0x08, 0x15, 0x16,
    0x12, 0x12, 0x14, 0x14, 0x0A, 0x0A, 0x0C, 0x0C,

    WRITE_COMMAND_8, 0x60,
    WRITE_BYTES, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_COMMAND_8, 0x61,
    WRITE_BYTES, 4, 0xF8, 0x0A, 0x13, 0x56,
    WRITE_COMMAND_8, 0x62,
    WRITE_BYTES, 4, 0xF8, 0x0B, 0x13, 0x56,
    WRITE_COMMAND_8, 0x63,
    WRITE_BYTES, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_COMMAND_8, 0x64,
    WRITE_BYTES, 6, 0x38, 0x20, 0x72, 0xF8, 0x13, 0x56,
    WRITE_COMMAND_8, 0x65,
    WRITE_BYTES, 6, 0x78, 0x1A, 0x70, 0x0B, 0x56, 0x13,
    WRITE_COMMAND_8, 0x66,
    WRITE_BYTES, 6, 0x38, 0x24, 0x72, 0xFC, 0x13, 0x56,
    WRITE_COMMAND_8, 0x68,
    WRITE_BYTES, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,
    WRITE_COMMAND_8, 0x69,
    WRITE_BYTES, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,

    WRITE_COMMAND_8, 0x6A,
    WRITE_BYTES, 2, 0x00, 0x00,

    WRITE_C8_D8, 0x3A, 0x05, // COLMOD: 16 bits / pixel (RGB565)
    WRITE_C8_D8, 0x36, 0x00, // MADCTL

    WRITE_COMMAND_8, 0x7C,
    WRITE_BYTES, 2, 0xB6, 0x29,

    WRITE_C8_D8, 0xAC, 0x40,
    WRITE_C8_D8, 0xC3, 0x1A,
    WRITE_C8_D8, 0xC4, 0x24,
    WRITE_C8_D8, 0xC9, 0x2F,

    WRITE_COMMAND_8, 0xF0,
    WRITE_BYTES, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_COMMAND_8, 0xF1,
    WRITE_BYTES, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,
    WRITE_COMMAND_8, 0xF2,
    WRITE_BYTES, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_COMMAND_8, 0xF3,
    WRITE_BYTES, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,

    WRITE_C8_D8, 0xB4, 0x0A,
    WRITE_C8_D8, 0x35, 0x00,

    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEE,

    WRITE_COMMAND_8, 0x11, // sleep out
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x29, // display on
    END_WRITE,
    DELAY, 20};

// Draws the 240 x 240 screens in the middle of the round glass. The offsets
// of the drawing library (TFT_*_OFFSET*) move them there. A fill of the whole
// screen also colours the glass around it, so an alert fills the circle.
class PanelGc9b72 final : public Arduino_TFT {
 public:
  PanelGc9b72(Arduino_DataBus* bus, const bool& bgr)
      : Arduino_TFT(bus, TFT_RST, 0, false, TFT_WIDTH, TFT_HEIGHT, TFT_COL_OFFSET1,
                    TFT_ROW_OFFSET1, TFT_COL_OFFSET2, TFT_ROW_OFFSET2),
        bgr_(bgr) {}

  bool begin(int32_t = GFX_NOT_DEFINED) override {
    _override_datamode = SPI_MODE0;
    return Arduino_TFT::begin(TFT_SPI_HZ);
  }

  void setRotation(uint8_t r) override {
    // Bits of the 0x36 command: 0x80 rows from the bottom, 0x40 columns from
    // the right, 0x20 rows and columns swapped, 0x08 blue before red.
    static constexpr uint8_t kOrder[] = {0x00, 0x60, 0xC0, 0xA0};
    Arduino_TFT::setRotation(r);
    _bus->beginWrite();
    _bus->writeC8D8(0x36, kOrder[_rotation & 3] | (bgr_ ? 0x08 : 0));
    _bus->endWrite();
  }

  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) override {
    const int16_t left = x + _xStart, top = y + _yStart;
    _bus->writeC8D16D16(0x2A, left, left + w - 1);
    _bus->writeC8D16D16(0x2B, top, top + h - 1);
    _bus->writeCommand(0x2C);   // the points follow
  }

  void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h,
                               uint16_t color) override {
    if (w == TFT_WIDTH && h == TFT_HEIGHT) {   // the whole screen
      x -= TFT_MARGIN;
      y -= TFT_MARGIN;
      w += 2 * TFT_MARGIN;
      h += 2 * TFT_MARGIN;
    }
    Arduino_TFT::writeFillRectPreclipped(x, y, w, h, color);
  }

  void invertDisplay(bool on) override { _bus->sendCommand(on ? 0x21 : 0x20); }
  void displayOn() override { _bus->sendCommand(0x29); }
  void displayOff() override { _bus->sendCommand(0x28); }

 protected:
  void tftInit() override {
    pinMode(TFT_RST, OUTPUT);
    for (uint8_t level : {HIGH, LOW, HIGH}) {
      digitalWrite(TFT_RST, level);
      delay(120);
    }
    _bus->batchOperation(kGc9b72Init, sizeof(kGc9b72Init));
  }

 private:
  const bool& bgr_;   // the colour order of the settings (Gfx.cpp)
};
