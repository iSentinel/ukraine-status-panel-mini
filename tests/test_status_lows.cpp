#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>

static size_t hostStrlcpy(char* dst,const char* src,size_t cap) {
  const size_t len=std::strlen(src);
  if(cap){
    const size_t n=len<cap-1?len:cap-1;
    std::memcpy(dst,src,n);dst[n]=0;
  }
  return len;
}
#define strlcpy hostStrlcpy
#include "StatusJson.h"
#undef strlcpy

class Capture : public smalltv::Sink {
 public:
  bool write(const char* data,size_t n) override {
    body.append(data,n);return true;
  }
  std::string body;
};

static void check(uint32_t heap,uint32_t block) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::StatusData status;
  status.hostname="usp-mini-ec64c9d85812";
  status.version="0.6.0";
  status.build="fbf153a1c2d3";
  smalltv::writeStatusHead(out,status);
  smalltv::writeStatusLows(out,heap,block);
  uspmini::TlsAdmission a;
  a.before(180000,100000,29012,6400);
  a.after(26000,12000,26964,2);
  a.profile=uspmini::PowerTrustProfile::Compact;
  smalltv::writePowerAdmission(out,a);
  uspmini::WeatherAdmission w;
  w.before(30400,20000,29012,6400);
  w.after(29000,19000,26964,1);
  w.admit();
  smalltv::writeWeatherAdmission(out,w);
  smalltv::writeStatusEnd(out);
  JsonDocument doc;
  assert(!deserializeJson(doc,sink.body));
  const auto weather=doc["miniWeatherTlsAdmission"];
  assert(strcmp(weather["stage"].as<const char*>(),"admitted")==0);
  assert(strcmp(weather["profile"].as<const char*>(),"x1")==0);
  assert(weather["roots"].as<uint16_t>()==1);
  assert(weather["postFree"].as<uint32_t>()==29000);
  const auto gate=doc["miniPowerTlsAdmission"];
  assert(strcmp(gate["stage"].as<const char*>(),"post-trust")==0);
  assert(gate["preFree"].as<uint32_t>()==180000);
  assert(gate["postFree"].as<uint32_t>()==26000);
  assert(gate["postNeed"].as<uint32_t>()==26964);
  assert(gate["roots"].as<uint16_t>()==2);
  assert(strcmp(gate["profile"].as<const char*>(),"ye1-x2")==0);
  assert(strcmp(doc["hostname"].as<const char*>(),"usp-mini-ec64c9d85812")==0);
  // The exact build next to the release number (issue #42).
  assert(strcmp(doc["version"].as<const char*>(),"0.6.0")==0);
  assert(strcmp(doc["build"].as<const char*>(),"fbf153a1c2d3")==0);
  if(heap==UINT32_MAX)assert(sink.body.find("\"lowHeap\"")==std::string::npos);
  else assert(doc["lowHeap"].is<uint32_t>() && doc["lowHeap"].as<uint32_t>()==heap);
  if(block==UINT32_MAX)assert(sink.body.find("\"lowBlk\"")==std::string::npos);
  else assert(doc["lowBlk"].is<uint32_t>() && doc["lowBlk"].as<uint32_t>()==block);
}
int main(){
  for(uint32_t a:{0u,32768u,65535u,65536u,180000u,UINT32_MAX})
    for(uint32_t b:{0u,65535u,100000u,UINT32_MAX})check(a,b);
  std::puts("PASS: 24 streamed status JSON cases");
}
