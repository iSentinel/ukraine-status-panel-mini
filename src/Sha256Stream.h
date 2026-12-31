// Sha256Stream.h — the hash that digestauth::hmac16Sha256() runs on, for the
// web page login (WebPortal.cpp) and the alert relay (MiniAlertRelay.cpp).
#pragma once
#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_random.h>
#include <psa/crypto.h>             // mbedTLS's hash, already linked for TLS
#else
#include <bearssl/bearssl_hash.h>   // br_sha256_*: BearSSL's hash, already linked for TLS
#endif

// The streaming SHA-256 that digestauth::hmac16Sha256() runs on: BearSSL's own
// hash (already linked for TLS), called directly. The context lives in the caller's frame.
#if defined(ARDUINO_ARCH_ESP32)
// ESP32: the same, with mbedTLS's hash. Since Arduino 4.0 (mbedTLS 4) it is
// reached through the PSA functions, and the chip's hash unit takes a small
// block of memory for each hash: with no memory left the hash can fail.
struct Sha256Stream {
  psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
  bool ok = false;

  // Also drops a hash that was never finished (an upload that broke off).
  void begin() {
    psa_hash_abort(&op);
    ok = psa_hash_setup(&op, PSA_ALG_SHA_256) == PSA_SUCCESS;
  }
  void add(const void* p, size_t n) {
    ok = ok && psa_hash_update(&op, static_cast<const uint8_t*>(p), n) == PSA_SUCCESS;
  }
  // False when any step failed. `out` is then random, so that a caller that
  // only compares hashes finds no match.
  bool finish(uint8_t out[32]) {
    size_t length = 0;
    ok = ok && psa_hash_finish(&op, out, 32, &length) == PSA_SUCCESS && length == 32;
    if (!ok) {
      psa_hash_abort(&op);
      esp_fill_random(out, 32);
    }
    return ok;
  }
};
#else
struct Sha256Stream {
  br_sha256_context ctx;
  void begin() { br_sha256_init(&ctx); }
  void add(const void* p, size_t n) { br_sha256_update(&ctx, p, n); }
  void finish(uint8_t out[32]) { br_sha256_out(&ctx, out); }
};
#endif
