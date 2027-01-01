// Host test of the SHA-256 of the ESP32 boards (src/Sha256Stream.h) with
// Arduino 4.0, where it goes through the PSA functions of mbedTLS 4.
//
// What is checked:
//   1. published examples give the published hash, in one piece or in many,
//      and one changed byte (a damaged firmware file) gives another hash;
//   2. a hash that was never finished does not disturb the next one;
//   3. when a step fails, finish() says so, and the next hash works again;
//   4. every hash gives its memory back: a failed one, and one whose object
//      goes away before finish();
//   5. the object cannot be copied: two owners would free the memory twice.
//
// The PSA functions are a stand-in (tests/host_psa). The chip's own hash
// unit is checked only on a device.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I src -I tests/host_psa tests/test_sha256_esp32.cpp -o /tmp/t && /tmp/t
#define ARDUINO_ARCH_ESP32 1
#include "Sha256Stream.h"

#include <cstdio>
#include <string>
#include <type_traits>

static_assert(!std::is_copy_constructible<Sha256Stream>::value, "one owner of a hash");
static_assert(!std::is_copy_assignable<Sha256Stream>::value, "one owner of a hash");

static int failures = 0;

static void check(bool good, const char* what) {
  if (good) return;
  ++failures;
  printf("FAILED: %s\n", what);
}

/** SHA-256 of `text` as hex, given to the hash in pieces of `piece` bytes. */
static std::string hashOf(Sha256Stream& sha, const std::string& text, size_t piece) {
  uint8_t out[32];
  sha.begin();
  for (size_t at = 0; at < text.size(); at += piece)
    sha.add(text.data() + at, text.size() - at < piece ? text.size() - at : piece);
  check(sha.finish(out), "a hash without an error is reported as good");
  char hex[65];
  for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", out[i]);
  return hex;
}

/** FIPS 180-2 examples, and a damaged copy of the long one. */
static void testKnownHashes() {
  Sha256Stream sha;
  const std::string text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  const std::string hash = "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1";
  check(hashOf(sha, "abc", 3) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "hash of abc");
  check(hashOf(sha, text, 56) == hash, "hash in one piece");
  check(hashOf(sha, text, 5) == hash, "hash in pieces");
  std::string damaged = text;
  damaged[30] ^= 1;
  check(hashOf(sha, damaged, 5) != hash, "a damaged file has another hash");
}

/** An upload that broke off, then a whole one with the same object. */
static void testAbandonedHash() {
  Sha256Stream sha;
  sha.begin();
  sha.add("left over", 9);
  check(hashOf(sha, "abc", 1) ==
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        "an unfinished hash does not disturb the next");
}

/** Each step fails in turn; the next hash works again. */
static void testFailedSteps() {
  for (Step step : {Step::Setup, Step::Update, Step::Finish}) {
    Sha256Stream sha;
    uint8_t out[32] = {};
    fakepsa::failAt = step;
    sha.begin();
    sha.add("abc", 3);
    check(!sha.finish(out), "a failed step is reported");
    fakepsa::failAt = Step::None;
    hashOf(sha, "abc", 3);
  }
}

/** The object goes away after begin(), or after add(), without finish(). */
static void testDestroyedHash() {
  for (bool withData : {false, true}) {
    {
      Sha256Stream sha;
      sha.begin();
      if (withData) sha.add("abc", 3);
      check(fakepsa::live == 1, "a started hash holds memory");
    }
    check(fakepsa::live == 0, "a hash that goes away gives its memory back");
  }
}

int main() {
  testDestroyedHash();
  testKnownHashes();
  testAbandonedHash();
  testFailedSteps();
  check(fakepsa::live == 0, "every hash gave its memory back");
  printf(failures ? "FAILED\n" : "all passed\n");
  return failures ? 1 : 0;
}
