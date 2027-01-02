#include "MiniLargeParts.h"
#if USP_FRAME_CANVAS
#include <math.h>
#include <string.h>
#include "Gfx.h"
#include "MiniFont.h"   // nextGlyph()

namespace uspmini {
namespace {
constexpr float kDegree = 3.14159265f / 180;

void sunPicture(FrameCanvas& c, float x, float y, float size, uint16_t color) {
  c.disc(x, y, size * 0.25f, color);
  for (int i = 0; i < 8; ++i) {
    const float dx = sinf(i * 45 * kDegree) * size, dy = cosf(i * 45 * kDegree) * size;
    c.line(x + dx * 0.36f, y + dy * 0.36f, x + dx * 0.47f, y + dy * 0.47f, size * 0.06f, color);
  }
}

void snowPicture(FrameCanvas& c, float x, float y, float size, uint16_t color) {
  const float width = size * 0.06f < 2 ? 2 : size * 0.06f;
  for (int i = 0; i < 6; ++i) {
    const float angle = i * 60 * kDegree;
    const float dx = sinf(angle) * size, dy = cosf(angle) * size;
    c.line(x, y, x + dx * 0.46f, y + dy * 0.46f, width, color);
    for (const float turn : {-60 * kDegree, 60 * kDegree})   // the two twigs of an arm
      c.line(x + dx * 0.28f, y + dy * 0.28f, x + dx * 0.28f + sinf(angle + turn) * size * 0.14f,
             y + dy * 0.28f + cosf(angle + turn) * size * 0.14f, width, color);
  }
}

/** What falls from the cloud, or lies under it. */
void underCloud(FrameCanvas& c, const RoundLook& look, float x, float y, float size,
                Condition weather) {
  const uint16_t sun = gfxTint(0xFE25);
  if (weather == Condition::Storm) {
    c.line(x + size * 0.04f, y + size * 0.16f, x - size * 0.08f, y + size * 0.32f, size * 0.07f, sun);
    c.line(x - size * 0.08f, y + size * 0.32f, x + size * 0.08f, y + size * 0.32f, size * 0.07f, sun);
    c.line(x + size * 0.08f, y + size * 0.32f, x - size * 0.04f, y + size * 0.48f, size * 0.07f, sun);
  } else if (weather == Condition::Fog) {
    for (const float row : {0.30f, 0.43f})
      c.line(x - size * 0.35f, y + size * row, x + size * 0.35f, y + size * row, size * 0.06f, look.muted);
  } else if (weather == Condition::Rain || weather == Condition::Drizzle) {
    for (const float drop : {-0.24f, 0.0f, 0.24f})
      c.line(x + size * (drop + 0.04f), y + size * 0.27f, x + size * (drop - 0.04f),
             y + size * 0.45f, size * 0.06f, look.accent);
  }
}

}  // namespace

void weatherPicture(FrameCanvas& c, const RoundLook& look, float x, float y, float size,
                    Condition weather) {
  const uint16_t cloud = gfxTint(0xBDDF);
  if (weather == Condition::Unknown) return;
  if (weather == Condition::Clear) return sunPicture(c, x, y, size, gfxTint(0xFE25));
  if (weather == Condition::Snow) return snowPicture(c, x, y, size, cloud);
  c.disc(x - size * 0.2f, y - size * 0.06f, size * 0.19f, cloud);
  c.disc(x + size * 0.06f, y - size * 0.16f, size * 0.25f, cloud);
  c.disc(x + size * 0.27f, y - size * 0.02f, size * 0.17f, cloud);
  c.line(x - size * 0.28f, y + size * 0.05f, x + size * 0.31f, y + size * 0.05f, size * 0.2f, cloud);
  underCloud(c, look, x, y, size, weather);
}

void sentenceCase(char* text) {
  bool first = true, degrees = false;
  while (*text) {
    const char* next = text;
    const uint16_t code = nextGlyph(next);
    const int bytes = int(next - text);
    if (!first && !degrees) {
      if (code >= 'A' && code <= 'Z') *text = char(code + 32);
      // The letters whose small form is the next one in this list.
      static const char pairs[][2][3] = {{"Ё", "ё"}, {"Є", "є"}, {"І", "і"}, {"Ї", "ї"}, {"Ґ", "ґ"}};
      for (const auto& pair : pairs)
        if (bytes == 2 && !memcmp(text, pair[0], 2)) memcpy(text, pair[1], 2);
      if (code >= 0x410 && code <= 0x42F) {
        const uint16_t small = code + 0x20;
        text[0] = char(0xC0 | small >> 6);
        text[1] = char(0x80 | (small & 0x3F));
      }
    }
    degrees = code == 0xB0;
    first = false;
    text += bytes;
  }
}
}  // namespace uspmini
#endif  // USP_FRAME_CANVAS
