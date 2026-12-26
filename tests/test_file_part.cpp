// Tries the checks for a file read in parts (src/MiniFilePart.h): is it the
// part that was asked for, and is it from the same version of the file.
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_file_part.cpp -o /tmp/test_file_part
//   /tmp/test_file_part
#include <cassert>
#include <cstdio>
#include <string>
#include "MiniFilePart.h"

using namespace uspmini;

// The parts of the backup source, as raw.githubusercontent.com answers them
// (Kyiv on 25 December 2026), and parts at the end of a smaller file.
static void checkGoodParts() {
  assert(samePart("bytes=-4096", "bytes 303327-307422/307423", 4096));
  assert(samePart("bytes=0-36863", "bytes 0-36863/307423", 36864));
  assert(samePart("bytes=32768-73727", "bytes 32768-73727/307423", 40960));
  assert(samePart("bytes=0-36863", "bytes 0-19999/20000", 20000));
  assert(samePart("bytes=0-36863", "bytes 0-36863/36864", 36864));
  assert(samePart("bytes=32768-73727", "bytes 32768-39999/40000", 7232));
  assert(samePart("bytes=-4096", "bytes 0-999/1000", 1000));
  assert(samePart("bytes=-4096", "bytes 0-4095/4096", 4096));
}

// A 206 answer with another part than the one asked for.
static void checkWrongParts() {
  const char* asked = "bytes=32768-73727";
  assert(!samePart(asked, "bytes 0-40959/307423", 40960));        // other place
  assert(!samePart(asked, "bytes 32769-73728/307423", 40960));    // one byte on
  assert(!samePart(asked, "bytes 32768-73726/307423", 40959));    // cut short
  assert(!samePart(asked, "bytes 32768-73728/307423", 40961));    // too long
  assert(!samePart(asked, "bytes 32768-73727/307423", 40959));    // other length
  assert(!samePart(asked, "bytes 32768-73727/307423", -1));       // no length
  assert(!samePart(asked, "bytes 32768-73727/73727", 40960));     // past the end
  assert(!samePart("bytes=-4096", "bytes 0-4095/307423", 4096));  // not the end
  assert(!samePart("bytes=-4096", "bytes 303328-307422/307423", 4095));
  assert(!samePart("bytes=0-36863", "bytes 9-0/307423", -8));
}

// "Content-Range" that is missing or cannot be read.
static void checkBadText() {
  const char* bad[] = {"", "bytes", "bytes 0-99", "bytes 0-99/", "bytes 0-99/*", "bytes */1000",
                       "bytes 0-99/1000 ", "bytes 0-99/1000, bytes 5-9/1000", "bytes -99/1000",
                       "items 0-99/1000", "bytes=0-99/1000", "0-99/1000", "bytes 0 - 99/1000",
                       "bytes +0-99/1000", "bytes 4294967296-4294967395/9999999999"};
  for (const char* got : bad) assert(!samePart("bytes=0-99", got, 100));
  assert(samePart("bytes=0-99", "bytes 0-99/1000", 100));
  for (const char* asked : {"", "bytes=", "bytes=0", "bytes=0-", "bytes=-", "0-99", "bytes=0-99,"})
    assert(!samePart(asked, "bytes 0-99/1000", 100));
}

static void checkVersion() {
  const std::string first = "\"" + std::string(64, 'a') + "\"";
  const std::string second = "\"" + std::string(63, 'a') + "b\"";
  FileVersion version;
  assert(version.accept(first.c_str()) && version.accept(first.c_str()));
  assert(!version.changed());
  assert(!version.accept(second.c_str()) && version.changed());
  // The version of the first part stays the one to compare with.
  assert(version.accept(first.c_str()) && !version.changed());
  version.forget();
  assert(version.accept(second.c_str()) && !version.changed());
}

// Without a strong mark nothing can be compared, so the part is refused.
// That is not a change of the file: reading it again would not help.
static void checkNoVersion() {
  const std::string tooLong = "\"" + std::string(80, 'a') + "\"";
  for (const char* etag : {"", "\"", "\"\"", "abc", "W/\"abc\"", "\"abc", tooLong.c_str()}) {
    FileVersion version;
    assert(!version.accept(etag) && !version.changed());
    assert(version.accept("\"abc\""));
    assert(!version.accept(etag) && !version.changed());
  }
}

int main() {
  checkGoodParts();
  checkWrongParts();
  checkBadText();
  checkVersion();
  checkNoVersion();
  std::puts("PASS: parts of a file: the right part, the same version");
}
