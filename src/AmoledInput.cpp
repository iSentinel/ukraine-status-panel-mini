#if defined(USP_BOARD_AMOLED216)
#include "AmoledInput.h"
#include <Arduino.h>
#include <Wire.h>
#include "MiniTouchPacket.h"
#include "board_amoled216.h"

namespace uspmini {
namespace {
constexpr uint8_t kTouchAddress = 0x5A;
constexpr uint8_t kPowerAddress = 0x34;
constexpr int16_t kScreenSize = 480;
constexpr uint32_t kTouchMs = 15;          // about 65 looks at the touch in a second
constexpr uint32_t kBatteryMs = 5000;
constexpr uint16_t kI2cTimeoutMs = 20;     // a chip that hangs must not stop the task
constexpr uint8_t kGesturesWaiting = 4;

QueueHandle_t s_gestures = nullptr;
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;   // for the two values below
FingerNow s_finger{};
BatteryState s_battery;
volatile uint8_t s_rotation = 0;           // how the picture is turned
volatile bool s_touched = false;           // the touch chip has news

void IRAM_ATTR touchNews() { s_touched = true; }

bool readTouch(TouchPoint& point) {
  uint8_t data[kTouchPacketBytes];
  Wire.beginTransmission(kTouchAddress);
  Wire.write(0xD0);
  Wire.write(0x00);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(kTouchAddress, kTouchPacketBytes) != kTouchPacketBytes) return false;
  for (uint8_t& value : data) value = uint8_t(Wire.read());
  // Tell the chip that this answer has been read.
  Wire.beginTransmission(kTouchAddress);
  Wire.write(0xD0);
  Wire.write(0x00);
  Wire.write(kTouchAck);
  if (Wire.endTransmission() != 0) return false;
  point = touchPoint(data, kScreenSize);
  return true;
}

bool readPower(uint8_t reg, uint8_t& value) {
  Wire.beginTransmission(kPowerAddress);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(kPowerAddress, uint8_t(1)) != 1) return false;
  value = uint8_t(Wire.read());
  return true;
}

// Switch one function of the power chip on; its other bits stay.
void setPowerBit(uint8_t reg, uint8_t bit) {
  uint8_t value;
  if (!readPower(reg, value)) return;
  Wire.beginTransmission(kPowerAddress);
  Wire.write(reg);
  Wire.write(uint8_t(value | 1 << bit));
  Wire.endTransmission();
}

void readBattery() {
  constexpr uint8_t registers[] = {0x00, 0x01, 0x34, 0x35, 0xA4};
  uint8_t v[sizeof(registers)];
  for (uint8_t i = 0; i < sizeof(registers); ++i) {
    if (!readPower(registers[i], v[i])) return;   // keep the last good state
  }
  const BatteryState now = batteryState(v[0], v[1], v[2], v[3], v[4]);
  portENTER_CRITICAL(&s_lock);
  s_battery = now;
  portEXIT_CRITICAL(&s_lock);
}

void lookAtTouch(GesturePolicy& policy) {
  TouchPoint point{false, 0, 0};
  // Ask the chip when it has news, and while a finger is on the glass.
  if (s_touched || policy.touching()) {
    s_touched = false;
    if (!readTouch(point)) point.down = false;
    point = turnedPoint(point, s_rotation, kScreenSize);
  }
  const Gesture found = policy.sample(millis(), point.down, point.x, point.y);
  if (found != Gesture::None) {
    const GestureEvent event{found, policy.x(), policy.y()};
    xQueueSend(s_gestures, &event, 0);   // full: the owner has touched too often, drop it
  }
  // After the gesture: who sees the finger gone can already take it.
  const FingerNow finger{policy.touching(), policy.x(), policy.y(), policy.pulledTop()};
  portENTER_CRITICAL(&s_lock);
  s_finger = finger;
  portEXIT_CRITICAL(&s_lock);
}

void inputTask(void*) {
  digitalWrite(TOUCH_RST, LOW);
  delay(10);
  digitalWrite(TOUCH_RST, HIGH);
  delay(100);
  setPowerBit(0x68, 0);   // look for a battery
  setPowerBit(0x30, 0);   // measure its voltage
  GesturePolicy policy(kScreenSize);
  uint32_t batteryAt = millis() - kBatteryMs;
  for (;;) {
    lookAtTouch(policy);
    if (uint32_t(millis() - batteryAt) >= kBatteryMs) {
      batteryAt = millis();
      readBattery();
    }
    delay(kTouchMs);
  }
}
}  // namespace

bool amoledInputBegin() {
  pinMode(TOUCH_RST, OUTPUT);
  pinMode(TOUCH_INT, INPUT_PULLUP);
  if (!Wire.begin(BOARD_I2C_SDA, BOARD_I2C_SCL, 400000)) return false;
  Wire.setTimeOut(kI2cTimeoutMs);
  s_gestures = xQueueCreate(kGesturesWaiting, sizeof(GestureEvent));
  if (!s_gestures) return false;
  attachInterrupt(digitalPinToInterrupt(TOUCH_INT), touchNews, FALLING);
  return xTaskCreatePinnedToCore(inputTask, "input", 4096, nullptr, 2, nullptr, 0) == pdPASS;
}

void amoledInputTurn(uint8_t rotation) { s_rotation = rotation; }

GestureEvent amoledGesture() {
  GestureEvent event{Gesture::None, 0, 0};
  if (s_gestures) xQueueReceive(s_gestures, &event, 0);
  return event;
}

FingerNow amoledFinger() {
  portENTER_CRITICAL(&s_lock);
  const FingerNow copy = s_finger;
  portEXIT_CRITICAL(&s_lock);
  return copy;
}

BatteryState amoledBattery() {
  portENTER_CRITICAL(&s_lock);
  const BatteryState copy = s_battery;
  portEXIT_CRITICAL(&s_lock);
  return copy;
}
}  // namespace uspmini
#endif  // USP_BOARD_AMOLED216
