#pragma once
#include <stdint.h>

namespace uspmini {
// Live status only. The compact legacy ESP8266 RTC crash ABI is separate.
constexpr uint32_t kUnknownHeapLow = UINT32_MAX;
class LiveHeapLows {
 public:
  void reset() {
    heap_=block_=kUnknownHeapLow;
    quiet_=20;
    sinceBlock_=10;
    ++generation_;
  }
  uint32_t generation() const { return generation_; }
  bool blockDue() const { return !quiet_ && sinceBlock_>=10; }
  void sample(uint32_t heap, uint32_t block, bool measuredBlock) {
    if(quiet_){--quiet_;return;}
    if(heap<heap_)heap_=heap;
    if(measuredBlock){
      sinceBlock_=1;
      if(block<block_)block_=block;
    }else if(sinceBlock_<10){
      ++sinceBlock_;
    }
  }
  uint32_t heap() const { return heap_; }
  uint32_t block() const { return block_; }
 private:
  uint32_t heap_=kUnknownHeapLow,block_=kUnknownHeapLow,generation_=0;
  uint8_t quiet_=0,sinceBlock_=10;
};
}
