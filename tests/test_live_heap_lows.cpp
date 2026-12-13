#include <cassert>
#include <cstdio>
#include "LiveHeapLows.h"

int main() {
  uspmini::LiveHeapLows s;
  s.reset();
  const auto gen=s.generation();
  for(unsigned i=0;i<20;++i){
    assert(!s.blockDue());
    s.sample(100,100,false);
  }
  assert(s.blockDue());
  assert(s.heap()==UINT32_MAX && s.block()==UINT32_MAX);
  s.sample(180000,100000,true);
  assert(s.heap()==180000 && s.block()==100000);
  for(unsigned i=0;i<9;++i){
    assert(!s.blockDue());
    s.sample(140000,0,false);
  }
  assert(s.blockDue());
  s.sample(130000,65535,true);
  assert(s.heap()==130000 && s.block()==65535);
  s.sample(65536,0,false);
  assert(s.heap()==65536 && s.block()==65535);
  s.sample(65535,0,false);
  assert(s.heap()==65535);
  s.sample(0,0,false);
  assert(s.heap()==0);
  s.sample(300000,90000,true);
  assert(s.heap()==0 && s.block()==65535);
  s.reset();
  assert(s.generation()!=gen);
  assert(s.heap()==UINT32_MAX && s.block()==UINT32_MAX);
  assert(!s.blockDue());
  std::puts("PASS: full-width heap lows, sampling cadence, zero, reset generation");
}
