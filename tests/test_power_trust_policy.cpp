#include <initializer_list>
#include "MiniPowerTrustPolicy.h"
#include <cassert>
#include <cstdio>
using namespace uspmini;
int main(){
  PowerTrustPolicy p;
  const auto compact=PowerTrustProfile::Compact,full=PowerTrustProfile::Full;
  assert(p.profile()==compact);
  for(int tls:{0,-1000,52,54,56,64}){
    assert(!p.finish(false,-1,tls)&&p.profile()==compact);
  }
  assert(!p.finish(false,403,62)&&p.profile()==compact);
  assert(!p.finish(false,0,62)&&p.profile()==compact);
  assert(!p.finish(true,200,62)&&p.profile()==compact);
  assert(p.finish(false,-1,62)&&p.profile()==full);
  assert(!p.finish(true,200,0)&&p.profile()==full);
  assert(p.finish(false,0,0)&&p.profile()==compact);
  assert(p.finish(false,-1,62)&&p.profile()==full);
  assert(p.finish(false,-1,62)&&p.profile()==compact);
  std::puts("PASS: compact trust fallback only for untrusted chain; no direct retry");
}
