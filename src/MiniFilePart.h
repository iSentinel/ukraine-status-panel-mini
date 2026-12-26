#pragma once
// Checks for a file that is read in parts, one HTTP request for each part
// ("Range: bytes=0-36863"). Code 206 alone does not say which part came, nor
// that all the parts are from the same version of the file:
//   - samePart() compares the server's "Content-Range" with the request;
//   - FileVersion compares the version mark ("ETag") of the parts.
//
// Plain code with no network calls. Tests: tests/test_file_part.cpp.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "MiniFlashText.h"
#ifndef PSTR
#define PSTR(s) (s)   // on a computer (the host tests)
#endif

namespace uspmini {

/** Reads a short text, kept in flash or in RAM, from left to right. */
class PartText {
 public:
  explicit PartText(const char* text) : text_(text) {}

  /** Pass over `word` (in flash) when it comes next. */
  bool skip(const char* word) {
    size_t n = 0;
    while (USP_TEXT_BYTE(word, n) && USP_TEXT_BYTE(text_, n) == USP_TEXT_BYTE(word, n)) ++n;
    if (USP_TEXT_BYTE(word, n)) return false;
    text_ += n;
    return true;
  }

  /** Read a whole number of 1 to 9 digits. */
  bool number(uint32_t& value) {
    unsigned digits = 0;
    value = 0;
    for (char c = next(); c >= '0' && c <= '9'; c = next()) {
      if (++digits > 9) return false;
      value = value * 10 + uint32_t(c - '0');
      ++text_;
    }
    return digits > 0;
  }

  /** True when the whole text was read. */
  bool end() const { return !next(); }

 private:
  char next() const { return char(USP_TEXT_BYTE(text_, 0)); }
  const char* text_;
};

/**
 * Check that the server sent the part of the file that was asked for.
 *
 * A part may be shorter than asked only where the file ends.
 *
 * @param asked   the request, "bytes=0-99" or, for the last bytes of the
 *                file, "bytes=-100".
 * @param got     "Content-Range" of the answer, "bytes 0-99/1234".
 * @param length  "Content-Length" of the answer, -1 when there is none.
 * @return true when all of them agree.
 */
inline bool samePart(const char* asked, const char* got, int length) {
  uint32_t first, last, total;
  PartText answer(got);
  if (!answer.skip(PSTR("bytes ")) || !answer.number(first) || !answer.skip(PSTR("-")) ||
      !answer.number(last) || !answer.skip(PSTR("/")) || !answer.number(total) || !answer.end())
    return false;
  if (first > last || last >= total || length < 0 || uint32_t(length) != last - first + 1)
    return false;

  uint32_t from, to;
  PartText request(asked);
  if (!request.skip(PSTR("bytes="))) return false;
  if (request.skip(PSTR("-"))) {
    if (!request.number(to) || !request.end()) return false;
    return last == total - 1 && first == (total > to ? total - to : 0);
  }
  if (!request.number(from) || !request.skip(PSTR("-")) || !request.number(to) || !request.end())
    return false;
  return first == from && last == (to < total ? to : total - 1);
}

/** Remembers which version of a file its first part came from. */
class FileVersion {
 public:
  /** Begin again: the next part may be of any version. */
  void forget() {
    tag_[0] = 0;
    changed_ = false;
  }

  /**
   * Check the version of the part that is coming; the first one is noted.
   *
   * Only a strong mark is good: "W/..." may stay the same when some bytes
   * of the file change.
   *
   * @param etag  "ETag" of the answer with its quotation marks, "" when
   *              the server sent none.
   * @return true when the part belongs to the version noted before.
   */
  bool accept(const char* etag) {
    const size_t length = strlen(etag);
    changed_ = false;
    if (length < 3 || length >= sizeof(tag_) || etag[0] != '"' || etag[length - 1] != '"')
      return false;
    if (tag_[0]) changed_ = strcmp(tag_, etag) != 0;
    else memcpy(tag_, etag, length + 1);
    return !changed_;
  }

  /** True when the last part was of another version than the first one. */
  bool changed() const { return changed_; }

 private:
  char tag_[72]{};          // GitHub sends 64 characters and two marks
  bool changed_ = false;
};
}  // namespace uspmini
