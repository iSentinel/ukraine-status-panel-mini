#pragma once
// What the finger does on the square glass (build flag USP_SQUARE_SCREEN):
// the curtain from the upper edge, all the screens from the lower edge, the
// battery window, and swipes between the screens. The owner's guide is in
// docs/AMOLED216.md.
//
// Pure rules and the places of the parts: MiniCurtain.h draws them there,
// and tests/test_glass_menu.cpp tries the rules on a computer.
#include <stdint.h>
#include "MiniGesture.h"

namespace uspmini {
/** A part of the glass. */
struct Area {
  int x, y, w, h;
  constexpr bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// ---- places on the glass, in points ----
constexpr Area kHomeWeatherArea{16, 218, 220, 186}, kHomePowerArea{244, 218, 220, 186};
/** The curtain ends above the line with the state of the alert. */
constexpr int kCurtainHeight = 412;
constexpr Area kLightArea{16, 64, 448, 56};
constexpr Area kBatteryArea{16, 336, 448, 46};
constexpr int kCurtainTiles = 3;
constexpr Area curtainTile(int i) { return {16 + 152 * i, 130, 144, 100}; }
constexpr int kScreenTiles = 9;   // screens shown at once
constexpr Area screenTile(int i) { return {16 + 152 * (i % 3), 62 + 116 * (i / 3), 144, 108}; }

/** The window above the screen. */
enum class Layer : uint8_t { None, Curtain, Screens, Battery };

/** What the panel has to do now. */
struct MenuAction {
  enum Kind : uint8_t { None, Next, Previous, Tap, Light, Night, Hold, Timer, Show } kind = None;
  int value = 0;     // Light: percent; Show: number of the screen
  int x = 0, y = 0;  // Tap: a place on the screen itself
};

/** Everything the rules look at. */
struct MenuInput {
  uint32_t now = 0;    // millis()
  FingerNow finger{};
  GestureEvent gesture{Gesture::None, 0, 0};
  uint8_t screens = 1;    // how many can be chosen
  bool calm = true;       // false: an alert is on, no window may cover it
  bool battery = false;   // the board has one
};

class GlassMenu {
 public:
  static constexpr uint32_t kIdleMs = 10000;   // a window closes by itself
  static constexpr int kDarkest = 5;           // percent: the screen stays readable

  MenuAction update(const MenuInput& in) {
    if (in.finger.down || in.gesture.kind != Gesture::None) touchedAt_ = in.now;
    if (!in.calm || uint32_t(in.now - touchedAt_) >= kIdleMs) layer_ = Layer::None;
    pulled_ = in.calm && layer_ == Layer::None ? in.finger.pulledTop : 0;
    const MenuAction light = slide(in.finger);
    const MenuAction action = react(in);
    return action.kind == MenuAction::None ? light : action;
  }
  /** The window could not be shown: a finger must not reach its parts. */
  void close() {
    layer_ = Layer::None;
    pulled_ = 0;
    sliding_ = false;
  }
  Layer layer() const { return layer_; }
  /** How much of the curtain can be seen: it follows the finger. */
  int curtainHeight() const {
    if (layer_ == Layer::Curtain) return kCurtainHeight;
    return pulled_ < kCurtainHeight ? pulled_ : kCurtainHeight;
  }
  /** Which nine screens are shown, from 0. */
  uint8_t part() const { return part_; }

 private:
  static MenuAction light(int x) {
    const int percent = (x - kLightArea.x) * 100 / kLightArea.w;
    return {MenuAction::Light, percent < kDarkest ? kDarkest : percent > 100 ? 100 : percent, 0, 0};
  }
  // The light follows a finger that has begun on its slider.
  MenuAction slide(const FingerNow& finger) {
    if (finger.down && !down_)
      sliding_ = layer_ == Layer::Curtain && kLightArea.has(finger.x, finger.y);
    down_ = finger.down;
    return down_ && sliding_ && layer_ == Layer::Curtain ? light(finger.x) : MenuAction{};
  }
  void open(Layer layer) { layer_ = layer; part_ = 0; pulled_ = 0; }

  MenuAction react(const MenuInput& in) {
    const GestureEvent& g = in.gesture;
    if (g.kind == Gesture::None) return {};
    switch (layer_) {
      case Layer::Curtain: return onCurtain(g, in.battery);
      case Layer::Screens: return onScreens(g, in.screens);
      case Layer::Battery:
        layer_ = Layer::None;
        return {};
      default: return onScreen(g, in.calm);
    }
  }
  MenuAction onScreen(const GestureEvent& g, bool calm) {
    if (g.kind == Gesture::PullTop && calm) open(Layer::Curtain);
    if (g.kind == Gesture::PullBottom && calm) open(Layer::Screens);
    if (g.kind == Gesture::Left) return {MenuAction::Next, 0, 0, 0};
    if (g.kind == Gesture::Right) return {MenuAction::Previous, 0, 0, 0};
    if (g.kind == Gesture::Tap) return {MenuAction::Tap, 0, g.x, g.y};
    return {};
  }
  MenuAction onCurtain(const GestureEvent& g, bool battery) {
    if (g.kind == Gesture::Up || g.kind == Gesture::PullBottom) layer_ = Layer::None;
    if (g.kind != Gesture::Tap) return {};
    if (g.y >= kCurtainHeight) layer_ = Layer::None;
    if (battery && kBatteryArea.has(g.x, g.y)) open(Layer::Battery);
    if (kLightArea.has(g.x, g.y)) return light(g.x);
    constexpr MenuAction::Kind kKinds[kCurtainTiles] = {MenuAction::Night, MenuAction::Hold, MenuAction::Timer};
    for (int i = 0; i < kCurtainTiles; ++i)
      if (curtainTile(i).has(g.x, g.y)) return {kKinds[i], 0, 0, 0};
    return {};
  }
  MenuAction onScreens(const GestureEvent& g, uint8_t screens) {
    if (g.kind == Gesture::Left && (part_ + 1) * kScreenTiles < screens) ++part_;
    if (g.kind == Gesture::Right && part_) --part_;
    if (g.kind == Gesture::Down || g.kind == Gesture::PullTop) layer_ = Layer::None;
    if (g.kind != Gesture::Tap) return {};
    layer_ = Layer::None;
    for (int i = 0; i < kScreenTiles; ++i) {
      const int screen = part_ * kScreenTiles + i;
      if (screen < screens && screenTile(i).has(g.x, g.y)) return {MenuAction::Show, screen, 0, 0};
    }
    return {};
  }

  Layer layer_ = Layer::None;
  uint32_t touchedAt_ = 0;
  int pulled_ = 0;
  uint8_t part_ = 0;
  bool down_ = false, sliding_ = false;
};
}  // namespace uspmini
