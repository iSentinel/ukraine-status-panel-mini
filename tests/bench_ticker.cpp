// Host comparison only. No live network and no TLS wall-clock measurement.
#include "MiniTickerStream.h"
#include <algorithm>
#include <memory>
#include <cstddef>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
using namespace uspmini;

struct Input {
  const std::string& bytes;
  size_t offset=0, reads=0;
  bool connected() const { return offset<bytes.size(); }
  bool expired() const { return false; }
  int available() const { return int(bytes.size()-offset); }
  int read(uint8_t* out, size_t n) {
    ++reads;
    n=std::min(n,bytes.size()-offset);
    memcpy(out,bytes.data()+offset,n);
    offset+=n;
    return int(n);
  }
  int next() {
    uint8_t value=0;
    return read(&value,1)==1?value:-1;
  }
};

// Count ArduinoJson requested bytes, excluding allocator bookkeeping.
struct Meter : ArduinoJson::Allocator {
  size_t live=0, peak=0, calls=0;
  struct alignas(std::max_align_t) Header { size_t size; };
  void* allocate(size_t n) override { return reallocate(nullptr,n); }
  void deallocate(void* p) override {
    if(!p)return;
    auto* h=static_cast<Header*>(p)-1;
    live-=h->size;
    free(h);
  }
  void* reallocate(void* p,size_t n) override {
    auto* h=p?static_cast<Header*>(p)-1:nullptr;
    size_t before=h?h->size:0;
    auto* a=static_cast<Header*>(realloc(h,n+sizeof(Header)));
    assert(a);
    a->size=n; live=live-before+n;
    ++calls; peak=std::max(peak,live);
    return a+1;
  }
};

static CryptoRates buffered(Input& in,Meter* stats) {
  const size_t n=in.bytes.size();
  std::unique_ptr<char[]> body(new char[n+1]);
  assert(readHttpBody(in,int(n),false,body.get(),n)==int(n));
  body[n]=0;
  JsonDocument doc=stats?JsonDocument(stats):JsonDocument();
  assert(!deserializeJson(doc,body.get(),n));
  CryptoRates prices;
  assert(parseTicker(doc.as<JsonVariantConst>(),prices));
  return prices;
}

static CryptoRates streamed(Input& in) {
  std::unique_ptr<TickerStream<Input>> parser(
    new TickerStream<Input>(in,int(in.bytes.size()),false,[](){assert(false);}));
  CryptoRates prices;
  assert(parser->read(prices));
  return prices;
}

static volatile uint32_t sink;
int main(int argc,char**argv) {
  assert(argc==2);
  std::ifstream f(argv[1],std::ios::binary);
  std::string data((std::istreambuf_iterator<char>(f)),{});
  assert(data.size() && data.size()<=2048);
  Input old{data}, now{data}; Meter stats;
  auto a=buffered(old,&stats), b=streamed(now);
  assert(!stats.live && !memcmp(a.cents,b.cents,sizeof(a.cents)));
  std::printf("PASS bytes=%zu reads=%zu->%zu host_peak_requested=%zu->%zu heap_calls=%zu->1\n",
              data.size(),old.reads,now.reads,data.size()+1+stats.peak,
              sizeof(TickerStream<Input>),stats.calls+1);
  using Clock=std::chrono::steady_clock;
  constexpr int reps=5000;
  for(int trial=0;trial<7;++trial) {
    double us[2]{};
    for(int i=0;i<2;++i){
      const int which=(i+trial)%2;
      const auto start=Clock::now();
      for(int r=0;r<reps;++r){
        Input in{data};
        sink=(which?streamed(in):buffered(in,nullptr)).cents[0];
      }
      us[which]=std::chrono::duration<double,std::micro>(Clock::now()-start).count()/reps;
    }
    std::printf("host us/response buffered=%.3f streamed=%.3f\n",us[0],us[1]);
  }
}
