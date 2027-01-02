#pragma once
// The touch and the battery that the panel sees in the tests of the AMOLED
// board; see fake_input.cpp. Never on target include paths.
#include <Arduino.h>
#include <utility>

#if USP_SQUARE_SCREEN
#include "AmoledInput.h"

struct FakeInput {
  uspmini::GestureEvent gesture{uspmini::Gesture::None, 0, 0};
  uspmini::FingerNow finger{};
  uspmini::BatteryState battery{};
  uint8_t light = 55;   // brightness in percent, as the curtain sets it
};
extern FakeInput input;
#endif
