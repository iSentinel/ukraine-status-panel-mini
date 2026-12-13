// Exercise the production reader with short TLS reads and both HTTP framings.
#include "MiniTickerStream.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
using namespace uspmini;

struct FakeTls {
  const std::string& payload;
  size_t stride=128, pos=0, reads=0;
  bool timeout=false;
  bool expired() const { return timeout; }
  bool connected() const { return pos<payload.size(); }
  int available() const { return int(payload.size()-pos); }
  int read(uint8_t* dst, size_t n) {
    assert(n>0 && n<=128 && n<=payload.size()-pos);
    n=std::min(n,stride);
    memcpy(dst,payload.data()+pos,n);
    pos+=n;
    ++reads;
    return int(n);
  }
};

static const std::string sample=R"({"result":{"SOLUSD":{"c":["4.444","0"]},"XETHZUSD":{"c":["12.345"]},"XXBTZUSD":{"extra":[false,{"a":2}],"c":["132456.78","1"]}},"error":[]})";

static std::string chunked(const std::string& s) {
  std::string out;
  for(char c:s)out+="1\r\n"+std::string(1,c)+"\r\n";
  return out+"0\r\n\r\n";
}

static void check(const std::string& data,bool valid,int len,size_t stride=128,bool expired=false) {
  CryptoRates out;
  out.cents[0]=11;out.cents[1]=22;out.cents[2]=33;
  FakeTls tls{data,stride,0,0,expired};
  TickerStream<FakeTls> stream(tls,len,len<0,[](){assert(false);});
  bool ok=stream.read(out);
  assert(ok==valid);
  if(valid) {
    assert(out.cents[0]==13245678 && out.cents[1]==1235 && out.cents[2]==444);
    assert(tls.reads==(data.size()+stride-1)/stride);
  } else assert(out.cents[0]==11 && out.cents[1]==22 && out.cents[2]==33);
}


struct UnevenTls : FakeTls {
  bool zero=true;
  bool broken=false;
  int read(uint8_t* dst,size_t want){
    if(broken)return -1;
    if(zero){zero=false;return 0;}
    return FakeTls::read(dst,want);
  }
};
static int waits=0;

static void transportTests() {
  CryptoRates out;
  UnevenTls tls{{sample,3}};
  TickerStream<UnevenTls> parser(tls,sample.size(),false,[](){++waits;});
  assert(parser.read(out) && waits==1 && out.cents[2]==444);
  UnevenTls failed{{sample}};
  failed.broken=true;
  out.cents[2]=321;
  TickerStream<UnevenTls> bad(failed,sample.size(),false,[](){assert(false);});
  assert(!bad.read(out) && out.cents[2]==321);
  FakeTls both{sample};
  TickerStream<FakeTls> conflict(both,sample.size(),true,[](){assert(false);});
  assert(!conflict.read(out) && both.reads==0);
  const auto wrong=std::string("B;ext=1\r\n")+sample+"\r\n0\r\n\r\n";
  check(wrong,false,-1);
  const auto extra=sample.substr(0,sample.size()-1)+",\"new\":{\"a\":[true,1e5,null]}}";
  check(extra,true,extra.size());
}

int main(){
  transportTests();
  static_assert(sizeof(TickerStream<FakeTls>)<=384,"memory budget");
  const auto wire=chunked(sample);
  for(unsigned step:{1,2,7,64,127,128}) {
    check(sample,true,sample.size(),step);
    check(wire,true,-1,step);
  }
  for(size_t i=0;i<sample.size();++i)check(sample.substr(0,i),false,sample.size());
  for(size_t i=0;i<wire.size();++i)check(wire.substr(0,i),false,-1);
  check(sample,false,sample.size(),1,true);
  check(sample+"x",false,sample.size()+1);
  check(sample,false,sample.size()-1);
  check(sample,false,2049);
  check(wire.substr(0,wire.size()-5)+"0\r\nx\r\n\r\n",false,-1);
  const auto pad=sample+std::string(2048-sample.size(),' ');
  check(pad,true,2048);
  check(chunked(pad+" "),false,-1);
  for(auto pair : {std::pair<const char*,const char*>{"\"error\":[]","\"error\":[\"busy\"]"},
                   {"\"error\":[]","\"error\":[],\"error\":[]"},
                   {"\"SOLUSD\"","\"SOLUSD\":{\"c\":[\"1\"]},\"SOLUSD\""},
                   {"\"SOLUSD\"","\"NONE\""}, {"\"c\":","\"c\":[\"1\"],\"c\":"},
                   {"\"4.444\"","null"}, {"\"4.444\"","\"0.004\""},
                   {"\"4.444\"","\"4\\u0000.444\""}, {"\"4.444\"","\"nan\""},
                   {"\"4.444\"","5"}, {"\"4.444\"","\"1e5\""}, {"\"extra\":","\"extra\":[,],\"b\":"}}) {
    auto bad=sample;
    bad.replace(bad.find(pair.first),strlen(pair.first),pair.second);
    check(bad,false,bad.size());
  }
  puts("PASS: block reader, all prefix truncations, deadline, schema and atomic prices");
}
