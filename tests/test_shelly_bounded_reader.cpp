#include "prototypes/ShellyBoundedReader.h"
#include "MiniShelly.h"
#include <ArduinoJson.h>
#include <cassert>
#include <string>

struct Clock {
  uint32_t now=0;
  uint32_t operator()() const { return now; }
};
struct Source {
  std::string body;
  Clock& clock;
  uint32_t delay=0;
  size_t pos=0;
  void idle() { ++clock.now; }
  int next() {
    clock.now+=delay;
    return pos<body.size()?static_cast<unsigned char>(body[pos++]):-1;
  }
};

static bool parse(Source& source, int length, uint32_t budget=1500) {
  ShellyBoundedReader<Source,Clock> reader(source,source.clock,length,budget);
  if(!reader.valid())return false;
  JsonDocument filter,doc;
  for(unsigned i=0;i<3;++i)
    filter[uspmini::shellyField(uspmini::ShellyType::ThreePhase,i)]=true;
  if(deserializeJson(doc,reader,DeserializationOption::Filter(filter)))return false;
  if(!reader.finish())return false;
  for(unsigned i=0;i<3;++i){
    auto v=doc[uspmini::shellyField(uspmini::ShellyType::ThreePhase,i)];
    if(!v.is<float>()||!uspmini::plausibleVoltage(v.as<float>()))return false;
  }
  return true;
}

int main() {
  const std::string valid=R"({"a_voltage":212.4,"b_voltage":204.6,"c_voltage":198.9,"ignored":[1,2]})";
  Clock clock;
  auto check=[&](const std::string& body,int length,bool expected,uint32_t delay=0){
    clock.now=0;
    Source source{body,clock,delay};
    assert(parse(source,length)==expected);
  };
  check(valid,int(valid.size()),true);
  const std::string padded=valid+" \r\n\t";
  check(padded,int(padded.size()),true);
  check(valid+"garbage",int(valid.size()+7),false);
  check(valid,int(valid.size()+1),false);
  check(valid,int(valid.size()-1),false);
  check(valid,-1,false);
  check(valid,0,false);
  check(valid,2049,false);
  check(valid,int(valid.size()),false,100);
  check(valid,int(valid.size()),true,1);
  const std::string invalid=R"({"a_voltage":401,"b_voltage":204,"c_voltage":199})";
  check(invalid,int(invalid.size()),false);
  // Exact upper boundary, no extra body allocation.
  const std::string maximum=valid+std::string(2048-valid.size(),' ');
  check(maximum,2048,true);
  clock.now=0xfffffff0;
  Source wrap{valid,clock,1};
  assert(parse(wrap,int(valid.size())));
}
