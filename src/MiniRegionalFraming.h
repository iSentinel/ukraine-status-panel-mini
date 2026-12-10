#pragma once
#include "MiniHttpBody.h"
#include <stdint.h>
namespace uspmini {
// Streaming counterpart of readHttpBody. A -1 byte is not a success signal:
// the caller must explicitly require complete() after parsing the JSON.
template<class Reader> class FramedReader {
 public:
  FramedReader(Reader& raw,int expected,bool chunked,uint32_t limit=65536)
      :raw_(raw),limit_(limit),chunked_(chunked) {
    if(chunked_) failed_=expected>=0;
    else {
      failed_=expected<=0 || uint32_t(expected)>limit_;
      remaining_=failed_?0:uint32_t(expected);
    }
  }
  int next(){
    if(failed_ || complete_)return -1;
    if(!remaining_){
      if(!chunked_){complete_=true;return -1;}
      if(needCrlf_ && !crlf(raw_))return fail();
      int len=chunkLength(raw_,limit_-used_);
      if(len<0)return fail();
      if(!len){
        if(!crlf(raw_))return fail();
        complete_=true;return -1;
      }
      remaining_=uint32_t(len);
      needCrlf_=true;
    }
    const int c=raw_.next();
    if(c<0 || c>255)return fail();
    --remaining_;++used_;return c;
  }
  bool complete()const{return complete_&&!failed_;}
  uint32_t bytes()const{return used_;}
 private:
  int fail(){failed_=true;return -1;}
  Reader& raw_;
  uint32_t limit_,remaining_=0,used_=0;
  bool chunked_,needCrlf_=false,complete_=false,failed_=false;
};
}
