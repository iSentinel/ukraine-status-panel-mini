#pragma once
// Host stand-in for the hash functions of mbedTLS 4 (PSA Crypto API) that
// src/Sha256Stream.h calls. Like the ESP32 driver, a hash takes memory at
// its start and gives it back at its end: `live` counts what is still held.
// `failAt` names the step that fails, as when the chip has no memory left.
#include "../../host_include/ref_crypto.h"

typedef int psa_status_t;
constexpr psa_status_t PSA_SUCCESS = 0;
constexpr psa_status_t PSA_ERROR_INSUFFICIENT_MEMORY = -141;
constexpr psa_status_t PSA_ERROR_BAD_STATE = -137;
constexpr int PSA_ALG_SHA_256 = 0x02000009;

enum class Step { None, Setup, Update, Finish };

namespace fakepsa {
inline Step failAt = Step::None;
inline int live = 0;
}

struct psa_hash_operation_t {
  refcrypto::Sha256* hash;
};
#define PSA_HASH_OPERATION_INIT {nullptr}

inline psa_status_t psa_hash_abort(psa_hash_operation_t* op) {
  if (op->hash) --fakepsa::live;
  delete op->hash;
  op->hash = nullptr;
  return PSA_SUCCESS;
}

inline psa_status_t psa_hash_setup(psa_hash_operation_t* op, int algorithm) {
  if (op->hash || algorithm != PSA_ALG_SHA_256) return PSA_ERROR_BAD_STATE;
  if (fakepsa::failAt == Step::Setup) return PSA_ERROR_INSUFFICIENT_MEMORY;
  op->hash = new refcrypto::Sha256;
  op->hash->begin();
  ++fakepsa::live;
  return PSA_SUCCESS;
}

inline psa_status_t psa_hash_update(psa_hash_operation_t* op, const uint8_t* data, size_t size) {
  if (!op->hash || fakepsa::failAt == Step::Update) return PSA_ERROR_BAD_STATE;
  op->hash->add(data, size);
  return PSA_SUCCESS;
}

inline psa_status_t psa_hash_finish(psa_hash_operation_t* op, uint8_t* out, size_t room, size_t* length) {
  if (!op->hash || room < 32 || fakepsa::failAt == Step::Finish) return PSA_ERROR_BAD_STATE;
  op->hash->finish(out);
  *length = 32;
  return psa_hash_abort(op);
}
