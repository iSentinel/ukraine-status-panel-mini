#pragma once
#include <stddef.h>
namespace uspmini {
inline size_t httpBodyCapacity(int expected,bool chunked,size_t max) {
  if(chunked)return expected<0?max:0;
  return expected>0&&size_t(expected)<=max?size_t(expected):0;
}
// Strict bounded framing for the providers: Content-Length or plain chunked.
// Reject unsupported extensions/trailers rather than accepting ambiguous data.
template<class Reader> bool crlf(Reader& r) {
  return r.next()=='\r' && r.next()=='\n';
}
template<class Reader> int chunkLength(Reader& r,size_t limit) {
  size_t n=0;
  unsigned digits=0;
  for (;;) {
    const int c=r.next();
    if (c=='\r') return digits && r.next()=='\n'?int(n):-1;
    const int d=c>='0'&&c<='9'?c-'0':
                c>='a'&&c<='f'?c-'a'+10:
                c>='A'&&c<='F'?c-'A'+10:-1;
    if (d<0 || ++digits>8 || size_t(d)>limit ||
        n>(limit-size_t(d))/16) return -1;
    n=n*16+size_t(d);
  }
}
template<class Reader> bool readExact(Reader& r,char* dst,size_t n) {
  for(size_t i=0;i<n;++i) {
    const int c=r.next();
    if(c<0 || c>255) return false;
    dst[i]=char(c);
  }
  return true;
}
template<class Reader> int readHttpBody(Reader& r,int expected,bool chunked,
                                      char* dst,size_t capacity) {
  if (!chunked) {
    if (expected<=0 || size_t(expected)>capacity) return -2;
    return readExact(r,dst,size_t(expected))?expected:-1;
  }
  if (expected>=0) return -2;
  size_t used=0;
  for (;;) {
    const int n=chunkLength(r,capacity-used);
    if (n<0) return -2;
    if (!n) return crlf(r)?int(used):-2;
    if (!readExact(r,dst+used,size_t(n)) || !crlf(r)) return -1;
    used+=size_t(n);
  }
}
}
