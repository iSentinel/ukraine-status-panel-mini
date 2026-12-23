#pragma once
#include <stdint.h>
#include <string.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#endif
namespace uspmini {
struct alignas(4) Glyph { uint16_t cp; uint8_t rows[7]; };
struct PackedGlyph {
  uint32_t first, second;
  constexpr PackedGlyph(uint16_t cp, const uint8_t (&r)[7])
      : first(uint32_t(cp) | (uint32_t(r[0])<<16) | (uint32_t(r[1])<<21) | (uint32_t(r[2])<<26)),
        second(uint32_t(r[3]) | (uint32_t(r[4])<<5) | (uint32_t(r[5])<<10) | (uint32_t(r[6])<<15)) {}
};
static_assert(sizeof(PackedGlyph)==8, "Packed glyph size");
static const PackedGlyph kUaFont[] PROGMEM = {
  {0x2d, {0,0,0,31,0,0,0}},
  {0xb0, {12,18,18,12,0,0,0}},   // degree sign, as in "+5°C"
  {0x401, {10,0,31,16,30,16,31}},
  {0x404, {15,16,16,30,16,16,15}},
  {0x406, {14,4,4,4,4,4,14}},
  {0x407, {10,0,14,4,4,4,14}},
  {0x410, {14,17,17,31,17,17,17}},
  {0x411, {31,16,16,30,17,17,30}},
  {0x412, {30,17,17,30,17,17,30}},
  {0x413, {31,16,16,16,16,16,16}},
  {0x414, {14,10,10,10,18,31,17}},
  {0x415, {31,16,16,30,16,16,31}},
  {0x416, {21,21,14,4,14,21,21}},
  {0x417, {14,17,1,6,1,17,14}},
  {0x418, {17,17,19,21,25,17,17}},
  {0x419, {10,4,17,19,21,25,17}},
  {0x41a, {17,18,20,24,20,18,17}},
  {0x41b, {7,5,5,5,5,21,25}},
  {0x41c, {17,27,21,21,17,17,17}},
  {0x41d, {17,17,17,31,17,17,17}},
  {0x41e, {14,17,17,17,17,17,14}},
  {0x41f, {31,17,17,17,17,17,17}},
  {0x420, {30,17,17,30,16,16,16}},
  {0x421, {15,16,16,16,16,16,15}},
  {0x422, {31,4,4,4,4,4,4}},
  {0x423, {17,17,10,4,4,8,16}},
  {0x424, {4,14,21,21,14,4,4}},
  {0x425, {17,17,10,4,10,17,17}},
  {0x426, {18,18,18,18,18,31,1}},
  {0x427, {17,17,17,15,1,1,1}},
  {0x428, {21,21,21,21,21,21,31}},
  {0x429, {21,21,21,21,21,31,1}},
  {0x42a, {24,8,8,14,9,9,14}},
  {0x42b, {17,17,17,29,21,21,29}},
  {0x42c, {16,16,16,30,17,17,30}},
  {0x42d, {30,1,1,15,1,1,30}},
  {0x42e, {18,21,21,29,21,21,18}},
  {0x42f, {15,17,17,15,5,9,17}},
  {0x490, {3,30,16,16,16,16,16}},
};
// Copy into RAM before using byte or halfword fields. ESP8266 IROM
// requires aligned word reads, and direct field accesses can fault.
constexpr unsigned kGlyphCount = sizeof(kUaFont)/sizeof(kUaFont[0]);
inline bool readGlyph(unsigned index, Glyph& out) {
  if (index>=kGlyphCount) return false;
  uint32_t words[2];
#ifdef ARDUINO
  memcpy_P(words, &kUaFont[index], sizeof(words));
#else
  memcpy(words, &kUaFont[index], sizeof(words));
#endif
  out.cp=uint16_t(words[0]);
  for(unsigned i=0;i<3;++i) out.rows[i]=(words[0]>>(16+5*i))&31u;
  for(unsigned i=0;i<4;++i) out.rows[i+3]=(words[1]>>(5*i))&31u;
  return true;
}
// Sorted by code point; retain aligned Flash reads through readGlyph.
inline bool findGlyph(uint16_t cp,Glyph& out) {
  // The 32 consecutive Cyrillic capitals occupy indices 6..37.
  // Verify the code point and retain the generic search as a fallback.
  if(cp>=0x410 && cp<=0x42f && readGlyph(6u+cp-0x410u,out) && out.cp==cp)
    return true;
  unsigned lo=0,hi=kGlyphCount;
  while(lo<hi) {
    const unsigned mid=lo+(hi-lo)/2;
    if(!readGlyph(mid,out))return false;
    if(out.cp==cp)return true;
    if(out.cp<cp)lo=mid+1;
    else hi=mid;
  }
  return false;
}
template<class Draw>
inline void glyphRowRuns(uint8_t bits, Draw draw) {
  for (unsigned c=0;c<5;) {
    if (!(bits&(16u>>c))) { ++c; continue; }
    const unsigned start=c++;
    while (c<5 && (bits&(16u>>c))) ++c;
    draw(start,c-start);
  }
}
inline uint16_t nextGlyph(const char*& text) {
  uint8_t c=static_cast<uint8_t>(*text++);
  if (c<128) return c;
  if ((c&0xe0)==0xc0 && *text &&
      (static_cast<uint8_t>(*text)&0xc0)==0x80) {
    return static_cast<uint16_t>(((c&31)<<6)|(static_cast<uint8_t>(*text++)&63));
  }
  // Three-byte characters such as the apostrophe U+2019.
  if ((c&0xf0)==0xe0 && text[0] && text[1] &&
      (static_cast<uint8_t>(text[0])&0xc0)==0x80 && (static_cast<uint8_t>(text[1])&0xc0)==0x80) {
    const uint16_t cp=static_cast<uint16_t>(((c&15)<<12)|((static_cast<uint8_t>(text[0])&63)<<6)|
                                            (static_cast<uint8_t>(text[1])&63));
    text+=2;
    return cp;
  }
  return '?';
}
inline uint16_t capitalGlyph(uint16_t cp) {
  if (cp >= 0x430 && cp <= 0x44f) return cp - 0x20;
  switch (cp) {
    case 0x451: return 0x401;
    case 0x454: return 0x404;
    case 0x456: return 0x406;
    case 0x457: return 0x407;
    case 0x491: return 0x490;
    default: return cp;
  }
}
inline bool placeGlyphsFit(const char* name) {
  unsigned count=0;
  while (*name) {
    const char* start=name;
    const auto cp=capitalGlyph(nextGlyph(name));
    if (++count>37 || (cp=='?' && *start!='?')) return false;
    if (cp>=32 && cp<=126) continue;
    Glyph g;
    if (!findGlyph(cp,g)) return false;
  }
  return count>0;
}
inline unsigned glyphCount(const char* text) {
  unsigned n=0;
  while (*text) { nextGlyph(text); ++n; }
  return n;
}
inline int centeredWidth(const char* text, int scale) {
  const unsigned n=glyphCount(text);
  return n ? int(n*6-1)*scale : 0;
}
}
