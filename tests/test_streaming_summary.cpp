#include "StreamingSummary.h"
#include "MiniPowerPoll.h"
#include "MiniRegionalFraming.h"
#include <cassert>
#include <string>
#include <cstdio>
using namespace uspmini;
static bool same(const PowerSummary& a,const PowerSummary& b){
  return a.rev==b.rev&&a.at==b.at&&a.real==b.real&&a.nanos==b.nanos;
}
struct Raw {
  std::string data; size_t pos=0;
  int next(){return pos<data.size()?static_cast<unsigned char>(data[pos++]):-1;}
};
static bool receive(Raw& raw,int expected,bool chunked,int64_t now,PowerSummary& out){
  FramedReader<Raw> framed(raw,expected,chunked,StreamingSummary::kCap);
  StreamingSummary parser;
  for(int c=framed.next();c>=0;c=framed.next()){
    const char byte=char(c);if(!parser.feed(&byte,1))return false;
  }
  return framed.complete()&&parser.finish(now,out)&&out.real;
}
int main(){
  const std::string good=R"({"rev":42,"demo":false,"at":"2026-12-21T12:00:00Z"})";
  Stamp stamp;assert(parseStamp("2026-12-21T12:00:00Z",stamp));
  const PowerSummary old{7,stamp.epoch-30,true,0};
  unsigned cases=0;
  for(size_t n=0;n<=good.size();++n){
    for(size_t split=0;split<=n;++split){
      StreamingSummary parser;PowerSummary out=old;
      bool ok=parser.feed(good.data(),split)&&parser.feed(good.data()+split,n-split)&&parser.finish(stamp.epoch,out);
      assert(ok==(n==good.size()));
      if(ok)assert(out.rev==42&&out.real&&out.at==stamp.epoch);else assert(same(out,old));
      PowerPoll poll;assert(poll.next(0,true,true,false)==PowerRequest::Summary);
      assert(poll.finish(PowerRequest::Summary,0,ok,200));assert(poll.groupNext()==ok);
      ++cases;
    }
  }
  for(const auto& bad:{good+"x",good.substr(0,good.size()-1)+",\"rev\":43}",good.substr(0,good.size()-1)+",}"}){
    StreamingSummary parser;PowerSummary out=old;
    assert(!(parser.feed(bad.data(),bad.size())&&parser.finish(stamp.epoch,out)));assert(same(out,old));++cases;
  }
  StreamingSummary stale;PowerSummary out=old;assert(stale.feed(good.data(),good.size()));assert(!stale.finish(stamp.epoch+121,out));assert(same(out,old));
  char hex[16];snprintf(hex,sizeof(hex),"%zx",good.size());
  const std::string chunk=std::string(hex)+"\r\n"+good+"\r\n0\r\n\r\n";
  unsigned transport=0;
  for(bool chunked:{false,true}){
    const auto& wire=chunked?chunk:good;
    for(size_t n=0;n<=wire.size();++n){
      Raw raw{wire.substr(0,n)};PowerSummary result=old;
      const bool ok=receive(raw,chunked?-1:int(good.size()),chunked,stamp.epoch,result);
      assert(ok==(n==wire.size()));
      if(!ok)assert(same(result,old));
      ++transport;
    }
  }
  printf("PASS: %u HTTP framing cases\n",transport);
  printf("PASS: %u split/truncation/invalid cases plus stale summary\n",cases);
}
