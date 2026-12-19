#pragma once
// Read the lossless bitmap format of MiniSmoothFont.h in row-major order.
// No heap allocation or glyph buffer: packed nibbles are directly indexed,
// RLE is streamed, skipping whole runs when a cell crops an ink box.
#include <stdint.h>

namespace uspmini {

constexpr uint32_t kGlyphRleFlag = 0x80000000u;

template <class ReadByte>
class GlyphPixels {
 public:
  GlyphPixels(ReadByte read, uint32_t offset)
      : read_(read), offset_(offset & ~kGlyphRleFlag),
        compressed_((offset & kGlyphRleFlag) != 0) {}

  // For RLE, indices must be nondecreasing within one glyph.
  uint8_t at(uint32_t index) {
    if (!compressed_) {
      const uint8_t byte = read_(offset_ + index / 2);
      return index % 2 ? byte & 15 : byte >> 4;
    }
    while (index >= end_) {
      const uint8_t byte = read_(offset_++);
      end_ += (byte & 15) + 1;
      level_ = byte >> 4;
    }
    return level_;
  }

 private:
  ReadByte read_;
  uint32_t offset_;
  uint32_t end_ = 0;
  uint8_t level_ = 0;
  bool compressed_;
};

}  // namespace uspmini
