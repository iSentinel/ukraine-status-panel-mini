#include "MiniHostname.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace uspmini;
int main(){
  const uint8_t a[]={0xec,0x64,0xc9,0xd8,0x58,0x12};
  const uint8_t b[]={0x24,0x64,0xc9,0xa1,0xb2,0xc3};
  const uint8_t zero[6]={},multi[]={1,2,3,4,5,6};
  char name[kHostnameCapacity];
  // Empty, old automatic names (0.6.0 and before), names of other models
  // and invalid names all become the automatic name of this panel.
  for(const char* s: {"","usp-mini","usp-mini-ec64c9d85812",
                    "usp-mini-EC64C9D85812","usp-ultra","usp-ultra-a1b2c3",
                    "usp-pro-A1B2C3","usp-sdc2-000000","usp-c2-ffffff",
                    "usp-nmtv-123456","bad name","-bad","bad-","bad.local"}){
    assert(resolveHostname(s,"ultra",a,name));
    assert(strcmp(name,"usp-ultra-d85812")==0);
    assert(validHostname(name));
  }
  assert(resolveHostname("usp-ultra-d85812","ultra",b,name));
  assert(strcmp(name,"usp-ultra-a1b2c3")==0);
  for(const char* model:kHostModels){
    assert(resolveHostname("",model,a,name));
    char want[kHostnameCapacity];
    std::snprintf(want,sizeof(want),"usp-%s-d85812",model);
    assert(strcmp(name,want)==0&&validHostname(name));
  }
  // Names typed by hand stay, including ones that only look automatic.
  for(const char* s: {"Kitchen-Panel","usp-mini-1","usp-ultra-12345",
                    "usp-ultra-1234567","usp-ultra-a1b2cz","usp-kitchen-a1b2c3"}){
    assert(resolveHostname(s,"ultra",a,name));
    assert(strcmp(name,s)==0);
  }
  assert(resolveHostname("Kitchen-Panel","ultra",nullptr,name));
  for(auto mac:{static_cast<const uint8_t*>(nullptr),zero,multi}){
    assert(!resolveHostname("usp-mini","pro",mac,name));
    assert(strcmp(name,"usp-pro")==0);
  }
  char longName[33];memset(longName,'x',32);longName[32]=0;
  assert(!validHostname(longName));longName[31]=0;assert(validHostname(longName));
  std::puts("PASS: model and MAC tail, migration, custom name, invalid MAC and DNS bounds");
}
