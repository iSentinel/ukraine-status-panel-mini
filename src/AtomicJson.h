#pragma once
#include <ArduinoJson.h>

// Compare serialized bytes to the closed temporary file without allocating
// a second JSON document or storing a second copy of the serialized string.
template<class FileT> class JsonReadback {
  FileT& file_;
  uint8_t buffer_[64];
  size_t pos_=0,end_=0,remaining_;
  bool ok_=true;
 public:
  JsonReadback(FileT& file,size_t expected):file_(file),remaining_(expected){}
  size_t write(uint8_t b){return write(&b,1);}
  size_t write(const uint8_t* p,size_t n){
    if(!ok_)return 0;
    size_t done=0;
    while(done<n){
      if(pos_==end_){
        const size_t count=remaining_<sizeof(buffer_)?remaining_:sizeof(buffer_);
        if(!count||file_.read(buffer_,count)!=int(count)){ok_=false;break;}
        remaining_-=count;pos_=0;end_=count;
      }
      if(buffer_[pos_++]!=p[done]){ok_=false;break;}
      ++done;
    }
    return done;
  }
  bool complete()const{return ok_&&!remaining_&&pos_==end_;}
};
template<class FS> bool verifyJsonReadback(FS& fs,const JsonDocument& doc,
                                          const char* path,size_t expected){
  auto file=fs.open(path,"r");
  if(!file)return false;
  bool ok=false;
  if(file.size()==expected){
    JsonReadback<decltype(file)> compare(file,expected);
    ok=serializeJson(doc,compare)==expected&&compare.complete();
  }
  file.close();return ok;
}

// Keep the previous config intact on short writes or failed publication.
// LittleFS rename replaces an existing file atomically. The temporary path
// must be on the same filesystem and owned exclusively by this writer.
template <typename FileSystem>
bool saveJsonAtomicallyImpl(FileSystem& fs, const JsonDocument& doc,
                         const char* target, const char* temporary,bool verify) {
  // A document that ran out of memory while it was built is valid JSON of
  // only part of the data. Saving it would replace the working config with
  // that part, and the next boot would use defaults for the rest.
  if (doc.overflowed()) return false;
  auto file = fs.open(temporary, "w");
  if (!file) return false;
  const size_t expected = measureJson(doc);
  const size_t written = serializeJson(doc, file);
  file.flush();
  // Checked three ways because any one alone can miss a short write: the
  // returned count, the deferred write error a buffered FS surfaces only
  // after flush(), and the file's own final size once closed.
  bool ok = written == expected && !file.getWriteError() && file.size() == expected;
  file.close();
  if(ok&&verify)ok=verifyJsonReadback(fs,doc,temporary,expected);
  if (ok) ok = fs.rename(temporary, target);
  // A failed rename or a short write must not leave the half-written
  // temporary file behind to be mistaken for a real save next boot.
  if (!ok) fs.remove(temporary);
  return ok;
}

template<class FS> bool saveJsonAtomicallyVerified(FS& fs,const JsonDocument& doc,
                                                   const char* target,const char* temporary){
  return saveJsonAtomicallyImpl(fs,doc,target,temporary,true);
}
