// Sha256Stream.h — the hash that digestauth::hmac16Sha256() runs on, for the
// web page login (WebPortal.cpp) and the alert relay (MiniAlertRelay.cpp).
#pragma once
#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <mbedtls/sha256.h>         // mbedTLS's hash, already linked for TLS
#else
#include <bearssl/bearssl_hash.h>   // br_sha256_*: BearSSL's hash, already linked for TLS
#endif

// The streaming SHA-256 that digestauth::hmac16Sha256() runs on: BearSSL's own
// hash (already linked for TLS), called directly. The context lives in the caller's frame.
#if defined(ARDUINO_ARCH_ESP32)
// ESP32: the same, with mbedTLS's hash (is224 = 0: SHA-256).
struct Sha256Stream {
  mbedtls_sha256_context ctx;
  void begin() { mbedtls_sha256_init(&ctx); mbedtls_sha256_starts(&ctx, 0); }
  void add(const void* p, size_t n) { mbedtls_sha256_update(&ctx, static_cast<const uint8_t*>(p), n); }
  void finish(uint8_t out[32]) { mbedtls_sha256_finish(&ctx, out); mbedtls_sha256_free(&ctx); }
};
#else
struct Sha256Stream {
  br_sha256_context ctx;
  void begin() { br_sha256_init(&ctx); }
  void add(const void* p, size_t n) { br_sha256_update(&ctx, p, n); }
  void finish(uint8_t out[32]) { br_sha256_out(&ctx, out); }
};
#endif
