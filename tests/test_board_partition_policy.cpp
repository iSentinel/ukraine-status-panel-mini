#include "BoardPartitionPolicy.h"
#include <array>
#include <cassert>
#include <cstdio>

using namespace uspmini;
using Layout=std::array<BoardPartition,5>;
static Layout layout(const AppBoardPolicy& p){
  const uint32_t fs=0x10000+2*p.slot;
  return {{{1,2,0x9000,0x5000,"nvs",false,false},
           {1,0,0xe000,0x2000,"otadata",false,false},
           {0,16,0x10000,p.slot,"app0",false,false},
           {0,17,0x10000+p.slot,p.slot,"app1",false,false},
           {1,130,fs,p.flash-fs,"spiffs",false,false}}};
}
int main(){
  const AppBoardPolicy boards[]={{"pro",0,0x800000,0x220000},
    {"nmtv",0,0x400000,0x180000},{"c2",12,0x400000,0x180000},
    {"sdc2",12,0x400000,0x180000}};
  unsigned cases=0;
  for(const auto& b:boards){
    const auto rows=layout(b);
    {BoardPartitionCheck c(b);for(auto p:rows)assert(c.add(p));
      assert(c.complete());assert(!c.add(rows[0]));assert(!c.complete());++cases;}
    {BoardPartitionCheck c(b);for(int i=4;i>=0;--i)assert(c.add(rows[i]));
      assert(c.complete());++cases;}
    for(unsigned i=0;i<5;++i){
      {
        BoardPartitionCheck c(b);
        for(unsigned j=0;j<5;++j){
          if(i!=j)assert(c.add(rows[j]));
        }
        assert(!c.complete());++cases;
      }
      for(unsigned j=0;j<7;++j){
        auto p=rows[i];
        switch(j){case 0:p.address+=4096;break;case 1:p.size-=4096;break;
          case 2:p.label="other";break;case 3:p.encrypted=true;break;
          case 4:p.readonly=true;break;case 5:p.type=0x40;break;
          case 6:p.subtype=0xff;break;}
        BoardPartitionCheck c(b);assert(!c.add(p));assert(!c.complete());++cases;
      }
    }
  }
  for(const AppBoardPolicy p: {AppBoardPolicy{"pro",12,0x800000,0x220000},
      AppBoardPolicy{"c2",0,0x400000,0x180000},
      AppBoardPolicy{"nmtv",0,0x800000,0x220000},
      AppBoardPolicy{"unknown",12,0x400000,0x180000}}){
    assert(!validBoardPolicy(p));++cases;
  }
  std::printf("PASS: %u partition policy cases\n",cases);
}
