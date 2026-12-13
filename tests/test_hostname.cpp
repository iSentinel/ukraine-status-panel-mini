#include "MiniHostname.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace uspmini;
int main(){
  const uint8_t a[]={0xec,0x64,0xc9,0xd8,0x58,0x12};
  const uint8_t b[]={0x24,0x64,0xc9,0xd8,0x58,0x12};
  const uint8_t zero[6]={},multi[]={1,2,3,4,5,6};
  char name[kHostnameCapacity];
  for(const char* s: {"","usp-mini","usp-mini-ec64c9d85812",
                    "usp-mini-EC64C9D85812","bad name","-bad","bad-","bad.local"}){
    assert(resolveHostname(s,a,name));
    assert(strcmp(name,"usp-mini-ec64c9d85812")==0);
    assert(validHostname(name));
  }
  assert(resolveHostname("usp-mini-ec64c9d85812",b,name));
  assert(strcmp(name,"usp-mini-2464c9d85812")==0);
  assert(resolveHostname("Kitchen-Panel",a,name));
  assert(strcmp(name,"Kitchen-Panel")==0);
  assert(resolveHostname("Kitchen-Panel",nullptr,name));
  for(auto mac:{static_cast<const uint8_t*>(nullptr),zero,multi}){
    assert(!resolveHostname("usp-mini",mac,name));
    assert(strcmp(name,"usp-mini")==0);
  }
  char longName[65];memset(longName,'x',64);longName[64]=0;
  assert(!validHostname(longName));longName[63]=0;assert(validHostname(longName));
  std::puts("PASS: default, full MAC, migration, custom name, invalid MAC and DNS bounds");
}
