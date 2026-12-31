#pragma once
// Touch and battery of the AMOLED board (board_amoled216.h).
//
// The main loop can stand still for seconds while it waits for an answer of
// a server, so a small task of its own reads the touch and the power chip.
// Only this task uses the I2C bus. The main loop takes the results here.
#if defined(USP_BOARD_AMOLED216)
#include "MiniBattery.h"
#include "MiniGesture.h"

namespace uspmini {
struct GestureEvent { Gesture kind; int16_t x, y; };
struct FingerNow { bool down; int16_t x, y, pulledTop; };

/** Start the task. False: no memory for it, the panel works without touch. */
bool amoledInputBegin();
/** Take the oldest finished gesture; its kind is None when there is none. */
GestureEvent amoledGesture();
/** Where the finger is now: for the curtain and the brightness slider. */
FingerNow amoledFinger();
/** The battery as it was read last, at most 5 seconds ago. */
BatteryState amoledBattery();
}  // namespace uspmini
#endif  // USP_BOARD_AMOLED216
