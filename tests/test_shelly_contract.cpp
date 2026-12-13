#include "MiniShelly.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <initializer_list>

using namespace uspmini;

int main() {
  const char* methods[]={"EM.GetStatus","EM1.GetStatus","PM1.GetStatus",
                         "Switch.GetStatus"};
  for(unsigned i=0;i<kShellyTypeCount;++i){
    char url[64], expected[64], tiny[8];
    auto type=ShellyType(i);
    snprintf(expected,sizeof(expected),"http://192.0.2.121/rpc/%s?id=0",methods[i]);
    assert(shellyUrl("192.0.2.121",type,url,sizeof(url)));
    assert(!strcmp(url,expected));
    assert(!shellyUrl("192.0.2.121",type,tiny,sizeof(tiny)));
    char longest[kShellyUrlCapacity];
    assert(shellyUrl("255.255.255.255",type,longest,sizeof(longest)));
    assert(strlen(longest)<sizeof(longest));
    if(type==ShellyType::Switch){
      assert(strlen(longest)+1==sizeof(longest));
      assert(!shellyUrl("255.255.255.255",type,longest,sizeof(longest)-1));
    }
    for(uint8_t p=0;p<3;++p){
      const char* fields[]={"a_voltage","b_voltage","c_voltage"};
      assert(!strcmp(shellyField(type,p),i==0?fields[p]:"voltage"));
    }
  }
  assert(validShellyHost("192.0.2.121"));
  assert(!validShellyHost(nullptr));
  for(const char* bad: {"","192.168.1","192.168.1.256","192.168.1.1/","https://192.168.1.1","192.168.1.1:80"}){
    assert(!validShellyHost(bad));
  }
  assert(plausibleVoltage(0)&&plausibleVoltage(400));
  assert(!plausibleVoltage(-0.01f)&&!plausibleVoltage(400.01f));
  assert(!plausibleVoltage(NAN)&&!plausibleVoltage(INFINITY));
  assert(voltageLevel(0)==VoltageLevel::None);
  assert(voltageLevel(196)==VoltageLevel::Low);
  assert(voltageLevel(207)==VoltageLevel::Normal);
  assert(voltageLevel(253)==VoltageLevel::Normal);
  assert(voltageLevel(264)==VoltageLevel::High);
  assert(voltageLevel(265)==VoltageLevel::VeryHigh);
  puts("PASS: Shelly model endpoints, IPv4, voltage fields and boundaries");
}
