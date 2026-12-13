#pragma once
// Experimental known-length body reader: a single client reference and
// wrap-safe deadline. Timing is a stateless policy, not an owned object.
#include <stddef.h>
#include <stdint.h>

template<class Client,class Timing>
class ShellyCompactReader {
 public:
  ShellyCompactReader(Client& client,int length,uint16_t budget)
      : client_(client), start_(Timing::now()), budget_(budget),
        left_(length>0&&length<=2048?uint16_t(length):0),
        failed_(!left_||!budget_) {}

  bool valid() const {return !failed_;}
  bool expired() const {return uint32_t(Timing::now()-start_)>=budget_;}
  int read(){
    if(failed_||!left_)return -1;
    while(!expired()){
      if(client_.available()>0){
        const int c=client_.read();
        if(c<0||c>255||expired())break;
        --left_;return c;
      }
      if(!client_.connected())break;
      Timing::idle();
    }
    failed_=true;return -1;
  }
  size_t readBytes(char* buffer,size_t length){
    size_t n=0;
    for(;n<length;++n){
      const int c=read();
      if(c<0)break;
      buffer[n]=char(c);
    }
    return n;
  }
  bool finish(){
    if(failed_||expired())return false;
    while(left_){
      const int c=read();
      if(c!=' '&&c!='\r'&&c!='\n'&&c!='\t')return false;
    }
    return !failed_&&!expired();
  }
 private:
  Client& client_;
  uint32_t start_;
  uint16_t budget_,left_;
  bool failed_;
};
