#include "MiniFlipFace.h"
#if USP_SQUARE_SCREEN
#include <stdio.h>
#include <stdlib.h>
#include "Gfx.h"
#include "MiniOutline.h"
#include "MiniOutlineFont.h"

namespace uspmini {
namespace {
/** A card with its number. The card is nearly black and the number is a soft
 *  white: this screen may stand for days, and the points of an AMOLED wear out. */
void drawCard(uint16_t* points, const FlipPlace& place, int value, bool large, bool seconds) {
  constexpr uint16_t kTop = 0x1082, kBottom = 0x0841;   // the darkest greys of the glass
  const Picture card{points, place.width, place.height};
  for (int y = 0; y < place.height; ++y) {
    const uint16_t color = gfxTint(y < place.height / 2 ? kTop : kBottom);
    for (int x = 0; x < place.width; ++x) points[y * place.width + x] = color;
  }
  char text[4] = "--";
  if (value >= 0) snprintf(text, sizeof(text), "%02u", unsigned(value) % 100);
  const TextSize size = large ? TextSize(246, seconds ? 1.28f : 1.65f) : TextSize(112);
  // The digits have no part below their line, so their middle is higher
  // than the middle of the line.
  constexpr float kDigit = .7f;   // height of a digit, of the size
  const float middle = place.height / 2.0f + size.points * size.stretch *
      (kDigit - float(kOutlineFlip.ascent + kOutlineFlip.descent) / kOutlineFlip.em) / 2;
  const float left = (place.width - outlineWidth(kOutlineFlip, text, size.points)) / 2;
  outlineText(card, kOutlineFlip, text, left, middle, size, gfxTint(0xBDF7));
}
}  // namespace

bool FlipFace::takeMemory(Card& card, const FlipPlace& place) {
  // Room for the larger of the two layouts. It is large: external memory.
  const size_t bytes = size_t(place.width) * place.height * sizeof(uint16_t);
  for (uint16_t** picture : {&card.before, &card.after})
    if (!*picture) *picture = static_cast<uint16_t*>(malloc(bytes));
  return card.before && card.after;
}

void FlipFace::change(Card& card, uint8_t index, int value, uint32_t now, bool animate) {
  if (value == card.value) return;
  card.turns = animate && card.value != kNone;
  card.startedAt = now;
  card.value = value;
  uint16_t* old = card.before;
  card.before = card.after;
  card.after = old;
  drawCard(card.after, flipPlace(index, seconds_), value, index != kFlipSeconds, seconds_);
}

bool FlipFace::draw(FrameCanvas& canvas, const Time& time, uint32_t now, bool animate) {
  if (time.seconds != seconds_) {
    reset();
    seconds_ = time.seconds;
  }
  const int values[kCards] = {time.hour, time.minute, time.second};
  canvas.clear(0);
  for (uint8_t i = 0; i < (seconds_ ? kCards : kCards - 1); ++i) {
    Card& card = cards_[i];
    if (!takeMemory(card, flipPlace(i, false))) return false;
    change(card, i, values[i], now, animate);
    const uint32_t passed = card.turns ? now - card.startedAt : kFlipFullMs;
    if (passed >= kFlipFullMs) card.turns = false;
    FlipPainter(canvas.pixels(), FrameCanvas::kWidth, flipPlace(i, seconds_))
        .draw(card.turns ? card.before : card.after, card.after, card.turns ? passed : kFlipFullMs);
  }
  return true;
}

bool FlipFace::turning() const {
  for (const Card& card : cards_)
    if (card.turns) return true;
  return false;
}

void FlipFace::reset() {
  for (Card& card : cards_) {
    card.value = kNone;
    card.turns = false;
  }
}
}  // namespace uspmini
#endif  // USP_SQUARE_SCREEN
