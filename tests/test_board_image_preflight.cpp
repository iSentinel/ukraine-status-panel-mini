#include "BoardImagePreflight.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace uspmini;
using Prefix=std::array<uint8_t,kAppPrefixBytes>;

static void le32(uint8_t* p,uint32_t value) {
  for(unsigned i=0;i<4;++i) p[i]=uint8_t(value>>(8*i));
}

static Prefix prefix(const AppBoardPolicy& p,const char* variant) {
  Prefix b{};
  b[0]=0xe9;b[1]=1;b[12]=uint8_t(p.chip);b[13]=uint8_t(p.chip>>8);b[23]=1;
  le32(b.data()+28,320);le32(b.data()+32,0xabcd5432);
  auto* id=b.data()+kAppIdentityOffset;
  std::memcpy(id,"USPMETA1",8);id[8]=1;id[9]=1;
  le32(id+12,p.flash);le32(id+16,p.slot);
  std::strncpy(reinterpret_cast<char*>(id+20),p.board,11);
  std::strncpy(reinterpret_cast<char*>(id+32),variant,23);
  return b;
}

int main() {
  constexpr AppBoardPolicy boards[]={
    {"c2",12,0x400000,0x180000},{"sdc2",12,0x400000,0x180000},
    {"nmtv",0,0x400000,0x180000},{"pro",0,0x800000,0x220000}
  };
  unsigned checks=0;
  for(const auto& p:boards) {
    for(const auto* suffix:{"","-noshelly","-nopower","-custom"}) {
      char variant[24];
      std::snprintf(variant,sizeof(variant),"%s%s",p.board,suffix);
      const auto b=prefix(p,variant);
      assert(appPreflight(b.data(),b.size(),p)==ImagePreflight::Ok);++checks;
      for(size_t n=0;n<b.size();++n) {
        assert(appPreflight(b.data(),n,p)==ImagePreflight::Short);++checks;
      }
      for(const auto& other:boards) {
        if(std::strcmp(other.board,p.board)!=0) {
          assert(appPreflight(b.data(),b.size(),other)!=ImagePreflight::Ok);++checks;
        }
      }
    }
  }
  const auto& p=boards[0];
  auto b=prefix(p,"c2");
  // Mutations in every semantic byte class, including canonical padding.
  for(size_t offset:{size_t(0),size_t(1),size_t(12),size_t(23),size_t(31),
                     size_t(32),size_t(288),size_t(296),size_t(297),size_t(298),
                     size_t(299),size_t(300),size_t(304),size_t(308),size_t(311),
                     size_t(320),size_t(323),size_t(344),size_t(351)}) {
    auto bad=b;
    bad[offset]^=0xff;
    assert(appPreflight(bad.data(),bad.size(),p)!=ImagePreflight::Ok);++checks;
  }
  assert(appPreflight(nullptr,b.size(),p)==ImagePreflight::Short);++checks;
  auto wrong=prefix(p,"c2-shelly");
  assert(appPreflight(wrong.data(),wrong.size(),p)==ImagePreflight::Variant);++checks;
  for(const auto& board:boards) {
    for(const char* suffix:{"-noshelly-touch","-nopower-touch"}) {
      char variant[24];
      std::snprintf(variant,sizeof(variant),"%s%s",board.board,suffix);
      const auto experimental=prefix(board,variant);
      assert(appPreflight(experimental.data(),experimental.size(),board)==ImagePreflight::Variant);
      ++checks;
    }
  }
  std::printf("PASS: %u prefix admission cases\n",checks);
}
