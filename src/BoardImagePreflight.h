#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "BoardImageIdentity.h"

namespace uspmini {
constexpr size_t kAppIdentityOffset=288;
constexpr size_t kAppPrefixBytes=kAppIdentityOffset+sizeof(BoardImageIdentity);

struct AppBoardPolicy {
  const char* board;
  uint16_t chip;
  uint32_t flash;
  uint32_t slot;
};

enum class ImagePreflight : uint8_t {
  Ok, Short, Header, Chip, Descriptor, Identity, Layout, Board, Variant
};

inline uint32_t imageLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1])<<8) |
         (uint32_t(p[2])<<16) | (uint32_t(p[3])<<24);
}

inline bool canonicalField(const uint8_t* p,size_t n,const char* s) {
  if(!s) return false;
  const size_t len=strlen(s);
  if(!len || len>=n || memcmp(p,s,len)!=0) return false;
  for(size_t i=len;i<n;++i) if(p[i]!=0) return false;
  return true;
}

inline bool variantField(const uint8_t* p,const char* board) {
  if(!board)return false;
  const size_t n=strlen(board);
  if(n==0 || n>=12 || memcmp(p,board,n)!=0) return false;
  if(canonicalField(p,24,board)) return true;
  return canonicalField(p+n,24-n,"-noshelly") ||
         canonicalField(p+n,24-n,"-nopower") ||
         canonicalField(p+n,24-n,"-custom");   // tools/build_custom.py
}

// Prefix admission only. Does NOT verify full image integrity, signature,
// partition geometry on the actual device, or authorize flash activation.
inline ImagePreflight appPreflight(const uint8_t* raw,size_t size,
                                   const AppBoardPolicy& policy) {
  if(!raw || size<kAppPrefixBytes) return ImagePreflight::Short;
  if(raw[0]!=0xe9 || raw[1]==0 || raw[1]>16 || raw[23]!=1)
    return ImagePreflight::Header;
  if((uint16_t(raw[12])|(uint16_t(raw[13])<<8))!=policy.chip)
    return ImagePreflight::Chip;
  const uint32_t segment=imageLe32(raw+28);
  if(segment<256+sizeof(BoardImageIdentity) || policy.slot<kAppPrefixBytes ||
     segment>policy.slot-32 || imageLe32(raw+32)!=0xabcd5432u)
    return ImagePreflight::Descriptor;
  const uint8_t* id=raw+kAppIdentityOffset;
  if(memcmp(id,"USPMETA1",8)!=0 || id[8]!=1 || id[9]!=1 || id[10] || id[11])
    return ImagePreflight::Identity;
  for(size_t i=56;i<64;++i) if(id[i]) return ImagePreflight::Identity;
  if(imageLe32(id+12)!=policy.flash || imageLe32(id+16)!=policy.slot)
    return ImagePreflight::Layout;
  if(!canonicalField(id+20,12,policy.board)) return ImagePreflight::Board;
  if(!variantField(id+32,policy.board)) return ImagePreflight::Variant;
  return ImagePreflight::Ok;
}
}  // namespace uspmini
