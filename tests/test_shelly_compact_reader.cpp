#include "MiniShellyCompactReader.h"
#include "MiniShelly.h"
#include <ArduinoJson.h>
#include <cassert>
#include <string>

struct Timing {
  static inline uint32_t ticks=0;
  static uint32_t now(){return ticks;}
  static void idle(){++ticks;}
};
struct Client {
  std::string body;
  uint32_t interval=0;
  bool hold=false;
  size_t pos=0;
  uint32_t start=Timing::now();
  size_t closeAt=SIZE_MAX;   // here available() says no once; the rest and the
  bool closed=false;         // end of the connection come right after that
  int available(){
    if(pos>=closeAt&&!closed){closed=true;return 0;}
    return pos<body.size()&&uint32_t(Timing::now()-start)>=(pos+1)*interval;
  }
  bool connected()const{return !closed&&(hold||pos<body.size());}
  int read(){assert(pos<body.size());return static_cast<unsigned char>(body[pos++]);}
};
static bool parse(Client& client,int size,uint16_t budget){
  ShellyCompactReader<Client,Timing> reader(client,size,budget);
  JsonDocument doc,filter;
  filter["voltage"]=true;
  if(!reader.valid()||deserializeJson(doc,reader,DeserializationOption::Filter(filter)))return false;
  if(!reader.finish()||!doc["voltage"].is<float>())return false;
  return uspmini::plausibleVoltage(doc["voltage"].as<float>());
}
int main(){
  const std::string json=R"({"voltage":220.2,"unused":[1,2]})";
  auto check=[&](std::string body,int size,bool expected,uint32_t delay=0,bool hold=false,uint32_t start=0){
    Timing::ticks=start;
    Client client{body,delay,hold};
    assert(parse(client,size,1500)==expected);
  };
  check(json,int(json.size()),true);
  check(json,int(json.size()),true,3);
  check(json,int(json.size()),false,200);
  check("",int(json.size()),false,1,true);
  check(json,int(json.size()+1),false,0,true);
  check(json,int(json.size()-1),false);
  check(json,-1,true);
  check(json,-1,true,3);
  check(json,-1,false,0,true);
  check(json+"junk",-1,false);
  check(json.substr(0,json.size()-1),-1,false);
  check("",-1,false);
  check(json+std::string(2048-json.size(),' '),-1,true);
  check(json+std::string(2049-json.size(),' '),-1,false);
  check(json,-2,false);
  check(json,0,false);
  check(json,2049,false);
  check(json+"junk",int(json.size()+4),false);
  check(json+" \r\n",int(json.size()+3),true);
  check(json,int(json.size()),true,2,false,0xfffffff0);
  check(json+std::string(2048-json.size(),' '),2048,true);
  check(R"({"voltage":401})",15,false);
  // The last bytes come together with the end of the connection, wherever
  // that happens. Spaces after the JSON are fine then too, other text is not.
  const std::string tails[]={""," \r\n","junk"," junk"};
  for(const std::string& tail:tails){
    const std::string body=json+tail;
    for(size_t at=0;at<body.size();++at)
      for(int size:{int(body.size()),-1}){
        Timing::ticks=0;
        Client client{body};
        client.closeAt=at;
        assert(parse(client,size,1500)==(tail.find("junk")==std::string::npos));
      }
  }
}
