// Letters filled from their outlines: widths, places, cut edges, holes.
#include "../src/MiniOutline.cpp"
#include "MiniOutlineFont.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace uspmini;

namespace {
constexpr int kWidth = 200, kHeight = 100;

struct Paper {
  std::vector<uint16_t> points = std::vector<uint16_t>(kWidth * kHeight, 0);
  Picture picture() { return {points.data(), kWidth, kHeight}; }
  uint16_t at(int x, int y) const { return points[y * kWidth + x]; }
  /** The first and the last column with something in it. */
  void columns(int& first, int& last) const {
    first = kWidth;
    last = -1;
    for (int i = 0; i < kWidth * kHeight; ++i) {
      if (!points[i]) continue;
      if (i % kWidth < first) first = i % kWidth;
      if (i % kWidth > last) last = i % kWidth;
    }
  }
};

void testWidths() {
  const float one = outlineWidth(kOutlineText, "Київ", 20);
  assert(one > 30 && one < 80);
  assert(std::fabs(outlineWidth(kOutlineText, "Київ", 40) - 2 * one) < .01f);   // any size
  assert(outlineWidth(kOutlineText, "", 20) == 0);
  // All digits are equally wide, so a clock does not jump.
  for (char digit[2] = "0"; digit[0] <= '9'; ++digit[0])
    assert(outlineWidth(kOutlineText, digit, 30) == outlineWidth(kOutlineText, "0", 30));
}

void testPlace() {
  Paper paper;
  const float end = outlineText(paper.picture(), kOutlineText, "88", 20, 50, 40, 0xFFFF);
  assert(std::fabs(end - 20 - outlineWidth(kOutlineText, "88", 40)) < .01f);
  int first, last;
  paper.columns(first, last);
  assert(first >= 20 && first < 26 && last < end && last > end - 6);
}

void testHole() {
  Paper paper;
  outlineText(paper.picture(), kOutlineText, "0", 50, 50, 80, 0xF800);
  int first, last;
  paper.columns(first, last);
  assert(paper.at((first + last) / 2, 50) == 0);        // the hole of the zero is free
  assert(paper.at(first + 6, 50) == 0xF800);            // and its side is full
}

void testEdges() {
  // Partly or wholly outside: only the visible points are drawn.
  const float places[][2] = {{-30, 50}, {190, 50}, {80, -5}, {80, 104}, {-900, 50}, {80, 900}};
  for (const auto& place : places) {
    Paper paper;
    outlineText(paper.picture(), kOutlineText, "Ж8", place[0], place[1], 60, 0xFFFF);
  }
  Paper broken;
  outlineText(broken.picture(), kOutlineText, "\xD0", 10, 50, 30, 0xFFFF);   // half a letter
  outlineText(broken.picture(), kOutlineText, "\xE6\x97\xA5", 10, 50, 30, 0xFFFF);   // not in the font
}
}  // namespace

int main() {
  testWidths();
  testPlace();
  testHole();
  testEdges();
  std::puts("PASS: letters from outlines");
}
