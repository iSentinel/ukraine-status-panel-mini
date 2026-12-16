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
  // Empty, old automatic names (0.6.0 and before) and invalid names all
  // become the automatic name of this panel.
  for(const char* s: {"","usp-mini","usp-mini-ec64c9d85812",
                    "usp-mini-EC64C9D85812","bad name","-bad","bad-","bad.local"}){
    assert(resolveHostname(s,"ultra",a,name));
    assert(strcmp(name,"usp-ultra-d85812")==0);
    assert(validHostname(name));
  }
  // Two MACs with other vendor parts but the same last three bytes get the
  // same name: the short form is not unique across vendors (documented).
  const uint8_t otherVendor[]={0x24,0x0a,0xc4,0xd8,0x58,0x12};
  assert(resolveHostname("","ultra",otherVendor,name));
  assert(strcmp(name,"usp-ultra-d85812")==0);
  assert(resolveHostname("","ultra",b,name));
  assert(strcmp(name,"usp-ultra-a1b2c3")==0);
  for(const char* model:kHostModels){
    assert(resolveHostname("",model,a,name));
    char want[kHostnameCapacity];
    std::snprintf(want,sizeof(want),"usp-%s-d85812",model);
    assert(strcmp(name,want)==0&&validHostname(name));
  }
  // Names typed by hand stay, including reserved ones saved before 0.6.1
  // (0.6.0 accepted usp-pro or usp-ultra-a1b2c3 as ordinary names).
  for(const char* s: {"Kitchen-Panel","usp-mini-1","usp-ultra-12345",
                    "usp-ultra-1234567","usp-ultra-a1b2cz","usp-kitchen-a1b2c3",
                    "usp-pro","usp-ultra-a1b2c3","usp-ultra-d85812","usp-c2-ffffff"}){
    assert(resolveHostname(s,"ultra",a,name));
    assert(strcmp(name,s)==0);
  }
  // Reserved names: the automatic form of any model.
  for(const char* s: {"usp-ultra","usp-ultra-a1b2c3","usp-pro-A1B2C3",
                    "usp-sdc2-000000","usp-c2-ffffff","usp-nmtv-123456"})
    assert(reservedHostname(s)&&!automaticHostname(s));
  // Network names ignore letter case, so upper-case forms are reserved too.
  for(const char* s: {"USP-ULTRA-d85812","Usp-Pro","USP-SDC2-ABCDEF",
                    "usp-C2-ffffff","uSP-nmTV","USP-ULTRA-D85812"})
    assert(reservedHostname(s)&&!automaticHostname(s));
  for(const char* s: {"usp-mini","usp-mini-ec64c9d85812","usp-kitchen-a1b2c3",
                    "usp-ultra-12345","usp-ultra-a1b2cz","usp-ultrax","Kitchen"})
    assert(!reservedHostname(s));
  // Saving: empty and custom names pass, a new reserved name is refused,
  // the reserved name already saved may be sent again unchanged.
  assert(acceptedHostname("","usp-pro"));
  assert(acceptedHostname("Kitchen-Panel",""));
  assert(!acceptedHostname("usp-pro",""));
  assert(!acceptedHostname("usp-ultra-a1b2c3","usp-ultra-000000"));
  assert(acceptedHostname("usp-ultra-a1b2c3","usp-ultra-a1b2c3"));
  assert(!acceptedHostname("USP-ULTRA-d85812",""));
  assert(!acceptedHostname("Usp-Pro","usp-pro"));
  assert(acceptedHostname("USP-PRO","USP-PRO"));
  assert(acceptedHostname("USP-Kitchen",""));
  // Upper-case names saved before 0.6.1 are names the owner typed: kept,
  // including the reserved form and USP-MINI (0.6.0 also kept it).
  for(const char* s: {"USP-PRO","USP-ULTRA-D85812","USP-MINI"}){
    assert(resolveHostname(s,"ultra",a,name));
    assert(strcmp(name,s)==0);
  }
  assert(!acceptedHostname("bad name",""));
  assert(!acceptedHostname(nullptr,""));
  assert(resolveHostname("Kitchen-Panel","ultra",nullptr,name));
  for(auto mac:{static_cast<const uint8_t*>(nullptr),zero,multi}){
    assert(!resolveHostname("usp-mini","pro",mac,name));
    assert(strcmp(name,"usp-pro")==0);
  }
  char longName[33];memset(longName,'x',32);longName[32]=0;
  assert(!validHostname(longName));longName[31]=0;assert(validHostname(longName));
  std::puts("PASS: model and MAC tail, migration, reserved names in any letter case, custom names, invalid MAC and DNS bounds");
}
