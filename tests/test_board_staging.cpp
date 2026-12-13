#include "BoardImageStaging.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
using namespace uspmini;
constexpr AppBoardPolicy kPro={"pro",0,0x800000,0x220000};
constexpr AppBoardPolicy kC2={"c2",12,0x400000,0x180000};
using Image=std::array<uint8_t,512>;
using Digest=std::array<uint8_t,32>;
static void le32(uint8_t* p,uint32_t x){
  for(unsigned i=0;i<4;++i)p[i]=uint8_t(x>>(8*i));
}
static Image fixture(){
  Image b{};
  b[0]=0xe9;b[1]=1;b[23]=1;
  le32(b.data()+28,320);le32(b.data()+32,0xabcd5432);
  auto* id=b.data()+kAppIdentityOffset;
  memcpy(id,"USPMETA1",8);id[8]=1;id[9]=1;
  le32(id+12,kPro.flash);le32(id+16,kPro.slot);
  memcpy(id+20,"pro",3);memcpy(id+32,"pro-noshelly",12);
  return b;
}
struct Mock {
  bool beginOK=true,writeOK=true,finishOK=true,readOK=true;
  unsigned begins=0,writes=0,ends=0,aborts=0,reads=0;
  size_t expected=0;
  std::vector<uint8_t> bytes;
  bool begin(const AppBoardPolicy& p,size_t n){
    ++begins;expected=n;return beginOK && strcmp(p.board,"pro")==0;
  }
  bool write(const uint8_t* p,size_t n){
    ++writes;if(!writeOK)return false;
    bytes.insert(bytes.end(),p,p+n);return true;
  }
  bool finish(){++ends;return finishOK;}
  void abort(){++aborts;}
  bool verifyReadback(size_t n,const uint8_t* digest){
    ++reads;return readOK && n==expected && n==bytes.size() && digest[0]==42;
  }
};
int main(){
  const auto b=fixture();Digest digest{};digest[0]=42;
  unsigned count=0;
  // Every split, including one before and one after the complete prefix.
  for(size_t split=0;split<=b.size();++split){
    Mock m;BoardImageStaging<Mock> s(m);
    assert(s.start(kPro,b.size(),digest.data()));
    assert(s.feed(b.data(),split));
    assert(m.begins==(split>=kAppPrefixBytes?1u:0u));
    assert(s.feed(b.data()+split,b.size()-split));
    assert(s.finish() && s.state()==StageState::Verified);
    assert(m.begins==1 && m.ends==1 && m.reads==1 && m.aborts==0);
    assert(m.bytes==std::vector<uint8_t>(b.begin(),b.end()));++count;
  }
  for(size_t n=0;n<b.size();++n){
    Mock m;BoardImageStaging<Mock> s(m);
    assert(s.start(kPro,b.size(),digest.data()));
    assert(s.feed(b.data(),n));
    assert(!s.finish() && s.state()==StageState::Failed);
    assert(m.ends==0 && m.reads==0);
    assert(m.aborts==(n>=kAppPrefixBytes?1u:0u));++count;
  }
  for(int failure=0;failure<9;++failure){
    Mock m;BoardImageStaging<Mock> s(m);
    if(failure==0)m.beginOK=false;
    if(failure==1)m.writeOK=false;
    if(failure==2)m.finishOK=false;
    if(failure==3)m.readOK=false;
    assert(s.start(failure==4?kC2:kPro,b.size(),digest.data()));
    if(failure==5){assert(!s.feed(b.data(),b.size()+1));}
    else if(failure==6){assert(s.feed(b.data(),400));s.cancel();}
    else if(failure==7){assert(s.feed(b.data(),b.size()));assert(!s.start(kPro,b.size(),digest.data()));}
    else if(failure==8){assert(s.feed(b.data(),b.size()));assert(!s.feed(b.data(),1));}
    else if(s.feed(b.data(),b.size())){assert(!s.finish());}
    assert(s.state()==StageState::Failed);
    if(failure==4 || failure==5)assert(m.begins==0);
    if(failure==0 || failure==2 || failure==3)assert(m.aborts==0);
    if(failure==1 || failure>=6)assert(m.aborts==1);
    ++count;
  }
  {Mock m;BoardImageStaging<Mock> s(m);assert(!s.start(kPro,kPro.slot,digest.data()));assert(!m.begins);++count;}
  {Mock m;BoardImageStaging<Mock> s(m);assert(!s.start(kPro,b.size(),nullptr));assert(!m.begins);++count;}
  {Mock m;BoardImageStaging<Mock> s(m);
    const AppBoardPolicy bad={"pro",0,0x400000,0x180000};
    assert(!s.start(bad,b.size(),digest.data()) && !m.begins);++count;}
  std::printf("PASS: %u staging cases; no activation API\n",count);
}
