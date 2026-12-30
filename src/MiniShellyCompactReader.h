#pragma once
// Experimental fixed-length or close-delimited body reader: a single client reference and
// wrap-safe deadline. Timing is a stateless policy, not an owned object.
#include <stddef.h>
#include <stdint.h>

template<class Client,class Timing>
class ShellyCompactReader {
 public:
  ShellyCompactReader(Client& client,int length,uint16_t budget)
      : client_(client), start_(Timing::now()), budget_(budget),
        left_(length==-1?2048:length>0&&length<=2048?uint16_t(length):0),
        failed_(!left_||!budget_), closeDelimited_(length==-1) {}

  bool valid() const {return !failed_;}
  bool expired() const {return uint32_t(Timing::now()-start_)>=budget_;}
  int read(){
    if(failed_||eof_||(!left_&&!closeDelimited_))return -1;
    while(!expired()){
      if(client_.available()>0){
        if(!left_)break; // Never consume a byte beyond the cap.
        const int c=client_.read();
        if(c<0||c>255||expired())break;
        --left_;return c;
      }
      if(!client_.connected()&&client_.available()<=0){   // see MiniBlockReader.h
        if(closeDelimited_&&!expired()){eof_=true;return -1;}
        break;
      }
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
    while(closeDelimited_?!eof_:left_!=0){
      const int c=read();
      if(c<0&&eof_&&!failed_)break;
      if(c!=' '&&c!='\r'&&c!='\n'&&c!='\t')return false;
    }
    return !failed_&&!expired();
  }
 private:
  Client& client_;
  uint32_t start_;
  uint16_t budget_,left_;
  bool failed_,closeDelimited_,eof_=false;
};
