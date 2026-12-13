#include "prototypes/ShellyBoundedReader.h"
#include "prototypes/ShellyPollSource.h"
#include <ArduinoJson.h>
#include <cassert>
#include <string>

struct Clock {
  uint32_t now=0;
  uint32_t operator()() const {return now;}
  void tick(){++now;}
};
struct Idle {
  Clock& clock;
  void operator()(){clock.tick();}
};
struct Client {
  Clock& clock;
  std::string body;
  uint32_t interval=1;
  bool hold=false;
  size_t pos=0;
  unsigned readCalls=0;
  uint32_t start=clock.now;
  int available() const {
    return pos<body.size() && uint32_t(clock.now-start)>=(pos+1)*interval;
  }
  bool connected() const {return hold||pos<body.size();}
  int read(){
    assert(available());
    ++readCalls;
    return static_cast<unsigned char>(body[pos++]);
  }
};

static bool parse(Client& client,int length,uint32_t budget) {
  Idle idle{client.clock};
  ShellyPollSource<Client,Idle> source(client,idle);
  ShellyBoundedReader<decltype(source),Clock> reader(source,client.clock,length,budget);
  JsonDocument doc;
  if(!reader.valid()||deserializeJson(doc,reader))return false;
  return reader.finish()&&doc["voltage"].is<float>();
}

int main(){
  const std::string json=R"({"voltage":218.7})";
  const int size=int(json.size());
  Clock clock;
  Client slow{clock,json,3};
  assert(parse(slow,size,1500));
  assert(slow.readCalls==json.size());
  assert(clock.now==json.size()*3);
  clock.now=0;
  Client stalled{clock,"",1,true};
  assert(!parse(stalled,size,1500));
  assert(clock.now==1500&&stalled.readCalls==0);
  clock.now=0;
  Client truncated{clock,json.substr(0,json.size()-1)};
  assert(!parse(truncated,size,1500));
  assert(clock.now<1500);
  clock.now=0;
  Client hungTail{clock,json,1,true};
  assert(!parse(hungTail,size+1,1500));
  assert(clock.now==1500);
  clock.now=0xfffffff0;
  Client wrap{clock,json,2};
  assert(parse(wrap,size,1500));
  clock.now=0;
  Client delayed{clock,json,200};
  assert(!parse(delayed,size,1500));
  assert(clock.now==1500);
  // A closed socket can still have buffered data: consume available first.
  clock.now=0;
  Client buffered{clock,json,0};
  Idle idle{clock};
  ShellyPollSource<Client,Idle> src(buffered,idle);
  assert(src.next()=='{');
}
