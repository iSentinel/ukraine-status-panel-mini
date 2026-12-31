// The full-screen flip clock: places, the fall, and that nothing is drawn
// outside the card. With a folder as argument it also saves pictures.
#include "MiniFlipFull.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace uspmini;

constexpr int kSize = 480;
constexpr uint16_t kOutside = 0x1234;   // a colour that no card has

static void testPlaces() {
  for (const bool seconds : {false, true}) {
    const FlipPlace h = flipPlace(kFlipHours, seconds), m = flipPlace(kFlipMinutes, seconds);
    // A turning card gets wider, but never reaches the other one or the edge.
    assert(h.x >= kFlipWiden / 2 && h.x + h.width + kFlipWiden / 2 <= m.x);
    assert(m.x + m.width + kFlipWiden / 2 <= kSize && h.y == m.y && h.y + h.height <= kSize);
  }
  const FlipPlace m = flipPlace(kFlipMinutes, true), s = flipPlace(kFlipSeconds, true);
  assert(s.y >= m.y + m.height && s.y + s.height <= kSize);
  assert(2 * s.x + s.width == kSize && s.width < m.width);   // small, in the middle
}

static void testFall() {
  assert(flipAngle(0) == 0 && flipAngle(kFlipFullMs) == 180 && flipAngle(5000) == 180);
  float before = 0, lowest = 180;
  bool landed = false;
  for (uint32_t ms = 0; ms <= kFlipFullMs; ++ms) {
    const float a = flipAngle(ms);
    assert(a >= 0 && a <= 180);
    if (!landed) assert(a >= before);          // it only falls until it lands
    else lowest = a < lowest ? a : lowest;
    landed = landed || a > 179;
    before = a;
  }
  assert(landed && lowest > 165 && lowest < 178);   // a small spring, seen but not wild
}

static void save(const std::string& folder, uint32_t ms, const std::vector<uint16_t>& frame) {
  std::ofstream out(folder + "/flip-" + std::to_string(ms) + ".ppm", std::ios::binary);
  out << "P6 480 480 255\n";
  for (const uint16_t c : frame) out << char((c >> 11) << 3) << char((c >> 5 & 63) << 2) << char((c & 31) << 3);
}

static void testDrawing(const char* folder) {
  const FlipPlace p = flipPlace(kFlipMinutes, false);
  std::vector<uint16_t> before(size_t(p.width) * p.height), after(before.size());
  for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) {
    before[size_t(y) * p.width + x] = (x / 32 + y / 32) % 2 ? 0xF800 : 0x8000;
    after[size_t(y) * p.width + x] = (x / 32 + y / 32) % 2 ? 0x07E0 : 0x0400;
  }
  for (uint32_t ms = 0; ms <= kFlipFullMs; ms += 10) {
    std::vector<uint16_t> frame(kSize * kSize, kOutside);
    FlipPainter(frame.data(), kSize, p).draw(before.data(), after.data(), ms);
    int red = 0, green = 0;
    for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x) {
      const uint16_t c = frame[size_t(y) * kSize + x];
      const bool room = y >= p.y && y < p.y + p.height && x >= p.x - kFlipWiden / 2 &&
                        x < p.x + p.width + kFlipWiden / 2;
      assert(room ? c != kOutside : c == kOutside);
      if (room) { red += (c >> 11) != 0; green += (c >> 5 & 63) != 0; }
    }
    if (ms == 0) assert(green == 0 && red > 0);
    if (ms == kFlipFullMs) {
      assert(red == 0 && green > 0);
      assert(frame[size_t(p.y + 60) * kSize + p.x + 40] == after[60 * size_t(p.width) + 40]);
    }
    if (folder && ms % 40 == 0) save(folder, ms, frame);
  }
}

int main(int argc, char** argv) {
  testPlaces();
  testFall();
  testDrawing(argc > 1 ? argv[1] : nullptr);
  std::puts("PASS: places, fall and drawing of the full-screen flip clock");
}
