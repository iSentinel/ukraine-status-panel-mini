// Stand-in for the touch and the battery of the AMOLED board
// (src/AmoledInput.h): a test puts the finger and the battery here. Never
// part of the firmware.
#include "fake_input.h"

#if USP_SQUARE_SCREEN
FakeInput input;

namespace uspmini {
bool amoledInputBegin() { return true; }
GestureEvent amoledGesture() { return std::exchange(input.gesture, {Gesture::None, 0, 0}); }
FingerNow amoledFinger() { return input.finger; }
BatteryState amoledBattery() { return input.battery; }
}  // namespace uspmini
#endif
