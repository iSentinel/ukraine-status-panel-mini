#pragma once
// The flip clock on the whole 480 x 480 glass: hours and minutes on two
// large cards, and the seconds on a small one when the owner wants them. A
// card whose number changes turns (MiniFlipFull.h).
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniFlipFull.h"

namespace uspmini {
class FlipFace {
 public:
  /** The time to show; -1: not known. `second` is -1 without the seconds. */
  struct Time { int hour, minute, second; bool seconds; };

  /**
   * Draw the clock.
   *
   * @param now     millis()
   * @param animate false: new numbers stand at once
   * @return false when there is no memory for the cards
   */
  bool draw(FrameCanvas& canvas, const Time& time, uint32_t now, bool animate);
  /** A card is turning: draw again as soon as possible. */
  bool turning() const;
  /** Another screen was shown: the next numbers stand at once. */
  void reset();

 private:
  static constexpr int kCards = 3, kNone = -2;
  /** One card: its old and its new picture. */
  struct Card {
    uint16_t* before = nullptr;
    uint16_t* after = nullptr;
    int value = kNone;       // the number of `after`
    uint32_t startedAt = 0;
    bool turns = false;
  };
  bool takeMemory(Card& card, const FlipPlace& place);
  void change(Card& card, uint8_t index, int value, uint32_t now, bool animate);
  Card cards_[kCards];
  bool seconds_ = false;
};
}  // namespace uspmini
