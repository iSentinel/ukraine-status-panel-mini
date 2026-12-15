#pragma once
// Host-only candidate: strict Content-Length and bounded read deadline.
// Source next(): byte, -1 for EOF/error, -2 for temporary lack of data.
// idle() must yield briefly and advance the monotonic clock.
// The clock returns uint32_t milliseconds. No firmware integration.
#include <stddef.h>
#include <stdint.h>

template<class Source, class Clock>
class ShellyBoundedReader {
 public:
  ShellyBoundedReader(Source& source, Clock& clock, int length,
                      uint32_t budget)
      : source_(source), clock_(clock), start_(clock()),
        budget_(budget), length_(length) {}

  bool valid() const { return length_ > 0 && length_ <= 2048 && budget_; }
  bool expired() const { return uint32_t(clock_()-start_) >= budget_; }

  int read() {
    if (!valid() || failed_ || used_ == size_t(length_)) return -1;
    while (!expired()) {
      const int c=source_.next();
      if(c==-2 && !expired()) { source_.idle(); continue; }
      if(c<0 || c>255 || expired()) break;
      ++used_;
      return c;
    }
    failed_=true;
    return -1;
  }

  size_t readBytes(char* buffer, size_t length) {
    size_t count=0;
    for (;count<length;++count) {
      const int c=read();
      if(c<0) break;
      buffer[count]=char(c);
    }
    return count;
  }

  // ArduinoJson may stop at the closing brace. Consume only whitespace
  // through the declared boundary; reject truncated or trailing content.
  bool finish() {
    if(!valid() || failed_ || expired()) return false;
    while(used_<size_t(length_)) {
      const int c=read();
      if(c!=' ' && c!='\r' && c!='\n' && c!='\t') return false;
    }
    return !failed_ && !expired();
  }

 private:
  Source& source_;
  Clock& clock_;
  uint32_t start_, budget_;
  int length_;
  size_t used_=0;
  bool failed_=false;
};
