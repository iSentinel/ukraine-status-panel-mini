#pragma once
#include "BoardImagePreflight.h"

namespace uspmini {
// Exact standard layouts. Unsupported boards or geometry fail closed.
inline bool validBoardPolicy(const AppBoardPolicy& p) {
  if(!p.board)return false;
  if(strcmp(p.board,"pro")==0)
    return p.chip==0 && p.flash==0x800000 && p.slot==0x220000;
  if(p.flash!=0x400000 || p.slot!=0x180000)return false;
  if(strcmp(p.board,"nmtv")==0)return p.chip==0;
  return p.chip==12 &&
    (strcmp(p.board,"c2")==0 || strcmp(p.board,"sdc2")==0);
}

struct BoardPartition {
  uint8_t type,subtype;
  uint32_t address,size;
  const char* label;
  bool encrypted,readonly;
};

// Track each exact entry once; reject extras, duplicate or protected entries.
class BoardPartitionCheck {
 public:
  explicit BoardPartitionCheck(const AppBoardPolicy& policy):policy_(policy){}
  bool add(const BoardPartition& p) {
    if(failed_ || !validBoardPolicy(policy_) || !p.label ||
       p.encrypted || p.readonly)return reject();
    const uint32_t slot=policy_.slot, fsAt=0x10000+2*slot;
    const BoardPartition expected[]={
      {1,2,0x9000,0x5000,"nvs",false,false},
      {1,0,0xe000,0x2000,"otadata",false,false},
      {0,16,0x10000,slot,"app0",false,false},
      {0,17,0x10000+slot,slot,"app1",false,false},
      {1,130,fsAt,policy_.flash-fsAt,"spiffs",false,false},
    };
    for(unsigned i=0;i<5;++i){
      const auto& e=expected[i];
      if(p.type!=e.type || p.subtype!=e.subtype)continue;
      if((seen_&(1u<<i)) || p.address!=e.address || p.size!=e.size ||
         strcmp(p.label,e.label)!=0)return reject();
      seen_|=1u<<i;
      return true;
    }
    return reject();
  }
  bool complete() const{return !failed_ && seen_==31;}
 private:
  bool reject(){failed_=true;return false;}
  AppBoardPolicy policy_;
  unsigned seen_=0;
  bool failed_=false;
};
} // namespace uspmini
