// RequestRules.h - bounds for the request line and the headers of a request
// to the web page (issue #95; the body limits are in PortalBodyLimit.h).
//
// Why: the web server of the ESP8266 core 3.1.2 reads the request line, each
// header line and the text lines of a multipart form with
// Stream::readStringUntil(), which has no length limit: a client could make
// the panel keep a line of any length in memory. The core also takes the
// last Content-Length header when there are several, and reads "12abc" as
// 12. The rules here say what the web page accepts instead:
//
//   one line           at most kMaxLine bytes                    else 431
//   header lines       at most kMaxHeaders                       else 431
//   all header lines   within kHeaderMs of the request line      else 408
//   Content-Length     once, digits only                         else 400
//   multipart form     only for the firmware upload (/update)    else 415
//   a request without a body (GET, HEAD, OPTIONS):
//     Content-Length   as above, and no more than 0              else 413
//     Transfer-Encoding  not taken                               else 501
// The web server does not read a body after such a request. Bytes sent as
// its body would stay on the connection and be read as the next request.
//
// Pure functions and a template, no Arduino types, so that
// tests/test_request_rules.cpp builds them on a computer.
#pragma once
#include <stddef.h>
#include <stdint.h>

// The header names compared below are kept in flash on the panel, to save
// RAM; on a computer they are plain text.
#if defined(ARDUINO)
#include <pgmspace.h>
#define REQRULES_WORD(text) PSTR(text)
#define REQRULES_BYTE(at) pgm_read_byte(at)
#else
#define REQRULES_WORD(text) (text)
#define REQRULES_BYTE(at) (*(at))
#endif

namespace reqrules {

// The longest line taken, in bytes, without its line end. The longest real
// lines are a Digest login (about 300 bytes) and a browser's User-Agent
// (about 200).
constexpr size_t kMaxLine = 1024;
// The most header lines a request may have. A browser sends about 15.
constexpr uint8_t kMaxHeaders = 64;
// The longest time from the request line to the end of the headers. On a
// home network they arrive in a few milliseconds; a client that sends them
// one byte at a time would otherwise hold the panel for 5 s per gap.
constexpr uint32_t kHeaderMs = 2000;

// How a line read ended (readLine()).
enum class LineEnd : uint8_t {
  Found,     // the end mark arrived: the line is complete
  TooLong,   // kMaxLine bytes arrived without the end mark: refuse (431)
  Quiet,     // nothing arrived for the idle time: the line is cut short,
             // as the core's own read does
  Late,      // the deadline passed: refuse (408)
  NoMemory,  // the line could not grow (no free memory): refuse (503)
};

// Reads one line from `from` into `out` (bytes are added with out += c,
// and out.length() must grow by one each time, else NoMemory),
// up to the byte `mark`, which is read but not added.
//   maxLen    the most bytes taken (kMaxLine)
//   idleMs    the longest wait for the next byte (the stream's timeout)
//   deadline  the time (now() value) by which the line must be complete;
//             0 for none
//   now       returns the time in milliseconds (millis())
//   wait      lets the network run while nothing has arrived (yield())
// `from` has read(), which returns the next byte or -1 when none is there.
template <class From, class Text, class Now, class Wait>
LineEnd readLine(From& from, char mark, size_t maxLen, uint32_t idleMs,
                 uint32_t deadline, Text& out, Now now, Wait wait) {
  size_t taken = 0;
  uint32_t lastData = now();
  while (true) {
    if (deadline && int32_t(now() - deadline) >= 0) return LineEnd::Late;
    const int c = from.read();
    if (c < 0) {
      if (now() - lastData >= idleMs) return LineEnd::Quiet;
      wait();
      continue;
    }
    if (char(c) == mark) return LineEnd::Found;
    if (taken >= maxLen) return LineEnd::TooLong;
    const size_t before = out.length();
    out += char(c);
    // A text that cannot grow keeps its old length: the line would be
    // short, so it must not pass as complete.
    if (out.length() != before + 1) return LineEnd::NoMemory;
    ++taken;
    lastData = now();
  }
}

// What the header lines of one request said, line by line (addHeader()).
struct Headers {
  uint8_t count = 0;         // header lines so far
  uint8_t lengths = 0;       // Content-Length lines so far
  bool lengthBad = false;    // a Content-Length that is not plain digits
  bool lengthNonZero = false;  // a Content-Length above 0
  bool chunked = false;      // a Transfer-Encoding line (a body in pieces)
  bool multipart = false;    // Content-Type: multipart/...
};

// True when `text` (of `len` bytes) starts with `word`, letters in any case.
// `word` is made with REQRULES_WORD().
inline bool startsWithWord(const char* text, size_t len, const char* word) {
  for (size_t i = 0;; ++i) {
    char b = char(REQRULES_BYTE(word + i));
    if (!b) return true;
    if (i >= len) return false;
    char a = text[i];
    if (a >= 'A' && a <= 'Z') a = char(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = char(b - 'A' + 'a');
    if (a != b) return false;
  }
}

// True when the first `len` bytes of `text` are exactly `word` (same
// letter case). `word` is made with REQRULES_WORD().
inline bool sameWord(const char* text, size_t len, const char* word) {
  for (size_t i = 0;; ++i) {
    const char b = char(REQRULES_BYTE(word + i));
    if (!b) return i == len;
    if (i >= len || text[i] != b) return false;
  }
}

// True when the web server reads a body after the request line `line`:
// only after POST, PUT, PATCH and DELETE, written exactly so. The core
// treats every other method word as a GET and reads no body after it
// (ESP8266 core 3.1.2, Parsing-impl.h).
inline bool methodTakesBody(const char* line, size_t len) {
  size_t word = 0;
  while (word < len && line[word] != ' ') ++word;
  return sameWord(line, word, REQRULES_WORD("POST")) ||
         sameWord(line, word, REQRULES_WORD("PUT")) ||
         sameWord(line, word, REQRULES_WORD("PATCH")) ||
         sameWord(line, word, REQRULES_WORD("DELETE"));
}

// The method word and the address of a request line, as the web server of
// the core takes them: the method is the text before the first space, the
// address the text between the first and the second space, up to a '?'.
struct Target {
  const char* method = nullptr;
  size_t methodLen = 0;
  const char* path = nullptr;
  size_t pathLen = 0;
};

// Fills `out` from the request line `line` (without its line end). False
// for a line without two spaces: the core refuses such a request.
inline bool splitRequestLine(const char* line, size_t len, Target& out) {
  size_t first = 0;
  while (first < len && line[first] != ' ') ++first;
  size_t second = first + 1;
  while (second < len && line[second] != ' ') ++second;
  if (second >= len) return false;
  out.method = line;
  out.methodLen = first;
  out.path = line + first + 1;
  out.pathLen = 0;
  while (first + 1 + out.pathLen < second && out.path[out.pathLen] != '?') ++out.pathLen;
  return true;
}

// The value of a header line after `name` and the colon, without the
// spaces around it: sets `value` and `valueLen`.
inline void headerValue(const char* line, size_t len, size_t nameLen,
                        const char*& value, size_t& valueLen) {
  size_t start = nameLen + 1;   // after the colon
  while (start < len && (line[start] == ' ' || line[start] == '\t')) ++start;
  size_t end = len;
  while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t')) --end;
  value = line + start;
  valueLen = end - start;
}

// True when `value` is 1 to 10 plain digits (no sign, no other letters).
inline bool plainNumber(const char* value, size_t len) {
  if (len == 0 || len > 10) return false;
  for (size_t i = 0; i < len; ++i) {
    if (value[i] < '0' || value[i] > '9') return false;
  }
  return true;
}

// True when the plain number `value` is 0 ("0", "000").
inline bool allZeros(const char* value, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    if (value[i] != '0') return false;
  }
  return true;
}

// Notes one header line (without its line end) in `h`.
inline void addHeader(Headers& h, const char* line, size_t len) {
  if (h.count < 255) ++h.count;
  const char* value = nullptr;
  size_t valueLen = 0;
  if (startsWithWord(line, len, REQRULES_WORD("content-length:"))) {
    if (h.lengths < 255) ++h.lengths;
    headerValue(line, len, 14, value, valueLen);
    if (!plainNumber(value, valueLen)) h.lengthBad = true;
    else if (!allZeros(value, valueLen)) h.lengthNonZero = true;
  } else if (startsWithWord(line, len, REQRULES_WORD("transfer-encoding:"))) {
    h.chunked = true;
  } else if (startsWithWord(line, len, REQRULES_WORD("content-type:"))) {
    headerValue(line, len, 12, value, valueLen);
    if (startsWithWord(value, valueLen, REQRULES_WORD("multipart/"))) h.multipart = true;
  }
}

// What the headers allow, when they have all arrived.
enum class HeadersVerdict : uint8_t {
  Accept,
  BadLength,       // Content-Length twice, or not plain digits: 400
  FormRefused,     // a multipart form outside the firmware upload: 415
  BodyNotTaken,    // a body announced where none is read (GET): 413
  PiecesNotTaken,  // Transfer-Encoding where no body is read (GET): 501
};

// The verdict for the headers `h` of a request.
//   takesBody      true for a request whose body the web server reads
//                  (methodTakesBody()), false for GET, HEAD and OPTIONS.
//   uploadAddress  true for the firmware upload (/update), the one
//                  address that reads a multipart form.
// With a body, its length against the limit of the address and
// Transfer-Encoding are judged later (PortalBodyLimit.h). Without one,
// nothing judges them later, so they are judged here.
inline HeadersVerdict checkHeaders(const Headers& h, bool takesBody, bool uploadAddress) {
  if (h.lengths > 1 || h.lengthBad) return HeadersVerdict::BadLength;
  if (!takesBody) {
    if (h.chunked) return HeadersVerdict::PiecesNotTaken;
    return h.lengthNonZero ? HeadersVerdict::BodyNotTaken : HeadersVerdict::Accept;
  }
  if (h.multipart && !uploadAddress) return HeadersVerdict::FormRefused;
  return HeadersVerdict::Accept;
}

}  // namespace reqrules
