#include "MiniShelly.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <initializer_list>

using namespace uspmini;

// True when `text` is taken as a whole answer of `type` with voltages.
static bool read(ShellyType type,const char* text,ShellyStatus& out) {
  ShellyScan scan(type);
  for(;*text&&!scan.closed();++text)if(!scan.feed(*text))return false;
  return scan.closed()&&scan.result(out);
}

static void testAnswers() {
  ShellyStatus out;
  // Answers as the devices send them, cut to the fields that matter.
  assert(read(ShellyType::Switch,"{\"id\":0,\"source\":\"init\",\"output\":true,\"apower\":8.9,"
      "\"voltage\":237.5,\"aenergy\":{\"total\":6.532,\"by_minute\":[45.199,47.141]},"
      "\"temperature\":{\"tC\":23.5,\"tF\":74.4}}\r\n",out));
  assert(out.count==1&&std::fabs(out.volts[0]-237.5f)<0.01f);
  for(auto type:{ShellyType::Em1,ShellyType::Pm1}){
    assert(read(type,"{ \"id\" : 0, \"voltage\" : 9 }",out)&&out.volts[0]==9);
  }
  const char* three="{\"id\":0,\"a_current\":4.029,\"a_voltage\":236.1,\"b_voltage\":0,"
      "\"c_voltage\":229.95,\"n_current\":null,\"user_calibrated_phase\":[]}";
  assert(read(ShellyType::ThreePhase,three,out)&&out.count==3);
  assert(std::fabs(out.volts[0]-236.1f)<0.01f&&out.volts[1]==0&&
         std::fabs(out.volts[2]-229.95f)<0.01f);
  // Spaces around a number and a long fraction are fine.
  assert(read(ShellyType::Switch,"{\"voltage\":\r\n 230.4 \r\n\t  }",out)&&
         std::fabs(out.volts[0]-230.4f)<0.01f);
  assert(read(ShellyType::Switch,"{\"voltage\":230.399993896484}",out)&&
         std::fabs(out.volts[0]-230.4f)<0.01f);
  assert(read(ShellyType::Switch,"{\"voltage\":0.5,\"a\":[{\"b\":[1]},2]}",out)&&out.volts[0]==0.5f);
  // The wrong model is chosen: no voltage under the name it uses.
  assert(!read(ShellyType::Switch,three,out));
  for(const char* bad:{"","[1]","error","{}","{\"voltage\":null}","{\"voltage\":\"230\"}",
      "{\"voltage\":401}","{\"voltage\":-1}","{\"voltage\":1.2.3}","{\"voltage\":}",
      "{\"voltage\":999999999999999}","{\"voltage\":230.1234567e3}","{\"voltage\":2 30}",
      "{\"voltage\":230.12345678901234567890e3}","{\"voltage\":23e1}","{\"voltage\":230.}",
      "{\"voltage\":0230}","{\"voltage\":230]","{\"a\":[1},\"voltage\":230}",
      "{\"a\":{\"b\":1],\"voltage\":230}","{\"voltage\":230","{\"xvoltage\":230}",
      "{\"voltage_long_name\":230}","{\"a\":{\"voltage\":230}}","{\"a\":[\"voltage\",230]}",
      "{\"a\":\"\\\"voltage\\\":230,\"}","{\"voltage\",230}",
      "{{{{{{{{{{{{{{{{\"voltage\":230}"}){
    out=ShellyStatus{};
    assert(!read(ShellyType::Switch,bad,out)&&out.count==0);
  }
}

int main() {
  testAnswers();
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
  puts("PASS: Shelly model endpoints, IPv4, answers and boundaries");
}
