// Sha256Stream.h — the hash that digestauth::hmac16Sha256() runs on, for the
// web page login (WebPortal.cpp) and the alert relay (MiniAlertRelay.cpp).
#pragma once
#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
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
// It is given back at the end, also when the hash was never finished.
class Sha256Stream {
 public:
  Sha256Stream() = default;
  // A copy would own the same block of memory twice.
  Sha256Stream(const Sha256Stream&) = delete;
  Sha256Stream& operator=(const Sha256Stream&) = delete;
  ~Sha256Stream() { psa_hash_abort(&op_); }

  // Also drops a hash that was never finished (an upload that broke off).
  void begin() {
    psa_hash_abort(&op_);
    ok_ = psa_hash_setup(&op_, PSA_ALG_SHA_256) == PSA_SUCCESS;
  }
  void add(const void* p, size_t n) {
    ok_ = ok_ && psa_hash_update(&op_, static_cast<const uint8_t*>(p), n) == PSA_SUCCESS;
  }
  // False when any step failed: `out` then holds no hash and must not be used.
  [[nodiscard]] bool finish(uint8_t out[32]) {
    size_t length = 0;
    ok_ = ok_ && psa_hash_finish(&op_, out, 32, &length) == PSA_SUCCESS && length == 32;
    if (!ok_) psa_hash_abort(&op_);
    return ok_;
  }

 private:
  psa_hash_operation_t op_ = PSA_HASH_OPERATION_INIT;
  bool ok_ = false;
};
#else
struct Sha256Stream {
  br_sha256_context ctx;
  void begin() { br_sha256_init(&ctx); }
  void add(const void* p, size_t n) { br_sha256_update(&ctx, p, n); }
  // Cannot fail here; the ESP32 one can.
  bool finish(uint8_t out[32]) { br_sha256_out(&ctx, out); return true; }
};
#endif
