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
  smalltv::writeStatusHead(out,status);
  smalltv::writeStatusLows(out,heap,block);
  smalltv::writeStatusEnd(out);
  JsonDocument doc;
  assert(!deserializeJson(doc,sink.body));
  assert(strcmp(doc["hostname"].as<const char*>(),"usp-mini-ec64c9d85812")==0);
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
