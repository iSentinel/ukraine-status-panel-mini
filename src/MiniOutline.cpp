#include "MiniOutline.h"
#include <math.h>
#include "MiniFont.h"   // nextGlyph()
#include "MiniSmoothColor.h"

namespace uspmini {
namespace {
constexpr int kSubRows = 4;          // a row is looked at in four places
constexpr int kShare = 64;           // a point covered in one of them
constexpr int kWidest = 512;         // points of one letter
constexpr int kCrossings = 32;       // of one row with the lines of a letter

/** The letter for a code; a missing one is a space. */
const OutlineLetter& findLetter(const OutlineFont& font, uint16_t code) {
  int low = 0, high = font.count - 1;
  while (low < high) {
    const int middle = (low + high) / 2;
    if (font.letters[middle].code < code) low = middle + 1;
    else high = middle;
  }
  return font.letters[low].code == code ? font.letters[low] : font.letters[0];
}

/** Places where one row crosses the lines of a letter, from left to right. */
struct Crossings {
  float x[kCrossings];
  int8_t way[kCrossings];   // +1: the line goes up, -1: down
  int count = 0;

  void add(float at, int8_t up) {
    if (count == kCrossings) return;
    int i = count++;
    for (; i > 0 && x[i - 1] > at; --i) {
      x[i] = x[i - 1];
      way[i] = way[i - 1];
    }
    x[i] = at;
    way[i] = up;
  }
};

/** Fills one letter. */
class LetterFiller {
 public:
  LetterFiller(const Picture& picture, const OutlineFont& font, const OutlineLetter& letter,
               float x, float base, TextSize size, uint16_t color)
      : picture_(picture), font_(font), letter_(letter), x_(x), base_(base),
        wide_(size.points / font.em), high_(wide_ * size.stretch), color_(color) {}

  void fill() {
    if (!letter_.lines) return;
    measure();
    if (right_ < left_) return;
    for (int y = top_; y <= bottom_; ++y) row(y);
  }

 private:
  int firstPoint() const { return letter_.first ? font_.ends[letter_.first - 1] : 0; }
  int lastPoint() const { return font_.ends[letter_.first + letter_.lines - 1]; }

  /** The part of the picture that the letter takes. */
  void measure() {
    int low = INT16_MAX, high = INT16_MIN, from = INT16_MAX, to = INT16_MIN;
    for (int i = firstPoint(); i < lastPoint(); ++i) {
      const int16_t* p = font_.points[i];
      if (p[0] < from) from = p[0];
      if (p[0] > to) to = p[0];
      if (p[1] < low) low = p[1];
      if (p[1] > high) high = p[1];
    }
    left_ = clip(floorf(x_ + from * wide_), picture_.width);
    right_ = clip(ceilf(x_ + to * wide_), picture_.width);
    if (right_ - left_ >= kWidest) right_ = left_ + kWidest - 1;
    top_ = clip(floorf(base_ - high * high_), picture_.height);
    bottom_ = clip(ceilf(base_ - low * high_), picture_.height);
  }
  static int clip(float value, int size) {
    return value < 0 ? 0 : value > size - 1 ? size - 1 : int(value);
  }

  /** Where the lines of the letter cross the height `y` (in its own units). */
  void cross(float y, Crossings& found) const {
    int from = firstPoint();
    for (int line = letter_.first; line < letter_.first + letter_.lines; ++line) {
      const int end = font_.ends[line];
      const int16_t* a = font_.points[end - 1];
      for (; from < end; ++from) {
        const int16_t* b = font_.points[from];
        if ((a[1] <= y) != (b[1] <= y))
          found.add(x_ + (a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1])) * wide_,
                    b[1] > a[1] ? 1 : -1);
        a = b;
      }
    }
  }

  /** Add the part from `from` to `to` of one of the places of a row. */
  void cover(float from, float to) {
    from = fmaxf(from - left_, 0);
    to = fminf(to - left_, right_ - left_ + 1);
    if (to <= from) return;
    const int first = int(from), last = int(to);
    if (first == last) {
      share_[first] += int((to - from) * kShare);
      return;
    }
    share_[first] += int((first + 1 - from) * kShare);
    for (int x = first + 1; x < last; ++x) share_[x] += kShare;
    share_[last] += int((to - last) * kShare);
  }

  void row(int y) {
    const int count = right_ - left_ + 1;
    for (int i = 0; i <= count; ++i) share_[i] = 0;
    for (int sub = 0; sub < kSubRows; ++sub) {
      Crossings found;
      cross((base_ - (y + (sub + .5f) / kSubRows)) / high_, found);
      int inside = 0;
      for (int i = 0; i + 1 < found.count; ++i) {
        inside += found.way[i];
        if (inside) cover(found.x[i], found.x[i + 1]);
      }
    }
    uint16_t* out = picture_.points + y * picture_.width + left_;
    for (int i = 0; i < count; ++i) {
      const unsigned level = (share_[i] * 15 + kShare * kSubRows / 2) / (kShare * kSubRows);
      if (level) out[i] = level >= 15 ? color_ : smoothMix(color_, out[i], level);
    }
  }

  const Picture& picture_;
  const OutlineFont& font_;
  const OutlineLetter& letter_;
  float x_, base_, wide_, high_;
  uint16_t color_;
  int left_ = 0, right_ = 0, top_ = 0, bottom_ = 0;
  uint16_t share_[kWidest + 1];
};
}  // namespace

float outlineWidth(const OutlineFont& font, const char* text, float points) {
  int32_t units = 0;
  while (*text) units += findLetter(font, nextGlyph(text)).advance;
  return units * points / font.em;
}

float outlineText(const Picture& picture, const OutlineFont& font, const char* text, float x,
                  float middle, TextSize size, uint16_t color) {
  const float unit = size.points / font.em;
  const float base = middle + (font.ascent + font.descent) / 2.0f * unit * size.stretch;
  while (*text) {
    const OutlineLetter& letter = findLetter(font, nextGlyph(text));
    LetterFiller(picture, font, letter, x, base, size, color).fill();
    x += letter.advance * unit;
  }
  return x;
}
}  // namespace uspmini
