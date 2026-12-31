// Stand-in for the touch and the battery of the AMOLED board
// (src/AmoledInput.h): a test puts the finger and the battery here. Never
// part of the firmware.
#include "fake_input.h"
#include "fake_world.h"

#if USP_SQUARE_SCREEN
FakeInput input;

uint8_t appBrightnessPct() { return input.light; }
void appSetBrightnessPct(uint8_t pct) { input.light = pct; }
void clockAskNight(bool on) { world.night = on; }
String netSSID() { return "Home-5G"; }
String netIP() { return "192.168.1.57"; }

namespace uspmini {
bool amoledInputBegin() { return true; }
void amoledInputTurn(uint8_t) {}
GestureEvent amoledGesture() { return std::exchange(input.gesture, {Gesture::None, 0, 0}); }
FingerNow amoledFinger() { return input.finger; }
BatteryState amoledBattery() { return input.battery; }
}  // namespace uspmini
#endif
