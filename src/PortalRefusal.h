#pragma once
// The answer to a request the panel does not carry out:
//
//   {"ok":false,"code":"invalid","error":"unknown page"}
//
// "code" is one of a few fixed words for programs (docs/LOCAL_API.md),
// "error" the reason in English for people.
#include "JsonStream.h"   // PSTR(), strlen_P(), memcpy_P()

namespace portalrefusal {
// The longest answer; a longer reason is cut. The answer is put together
// on the stack: a refusal must not need free memory.
constexpr size_t kBodySize = 160;

/** The usual code of an HTTP status. The caller names any other one. */
inline const char* usualCode(int status) {
  switch (status) {
    case 408: return PSTR("time");
    case 409: return PSTR("off");
    case 413:
    case 431: return PSTR("large");
    case 500: return PSTR("save");
    case 503: return PSTR("memory");
    default: return PSTR("invalid");   // 400, 415, 501
  }
}

/** Copies `text`, kept in flash, to `at`; returns the place behind it. */
inline char* copyFlash(char* at, const char* end, const char* text) {
  size_t size = strlen_P(text);
  if (size > size_t(end - at)) size = size_t(end - at);
  memcpy_P(at, text, size);
  return at + size;
}

/**
 * Writes the answer into `out` and returns its length. Both texts are kept
 * in flash and have no quotes, backslashes or line breaks.
 */
inline size_t writeBody(char (&out)[kBodySize], const char* code, const char* error) {
  constexpr size_t kTail = 2;   // the last quote and bracket always fit
  const char* const end = out + kBodySize - kTail;
  char* at = copyFlash(out, end, PSTR("{\"ok\":false,\"code\":\""));
  at = copyFlash(at, end, code);
  at = copyFlash(at, end, PSTR("\",\"error\":\""));
  at = copyFlash(at, end, error);
  *at++ = '"';
  *at++ = '}';
  return size_t(at - out);
}
}  // namespace portalrefusal
