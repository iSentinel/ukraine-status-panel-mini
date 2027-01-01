// The few parts of the TLS library that src/TlsPause.h needs, for host tests.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define BR_EC_secp256r1 23
#define BR_EC_curve25519 29

typedef struct {
  uint32_t supported_curves;
  int functions;   // stands for the functions of the real list
} br_ec_impl;

typedef struct {
  const br_ec_impl* iec;
} br_ssl_engine_context;

extern const br_ec_impl br_ec_all_m15;

inline void br_ssl_engine_set_ec(br_ssl_engine_context* engine, const br_ec_impl* curves) {
  engine->iec = curves;
}
