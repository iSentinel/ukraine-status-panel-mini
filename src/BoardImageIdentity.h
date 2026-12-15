#pragma once
#include <stddef.h>
#include <stdint.h>

namespace uspmini {
// ESP-IDF custom app descriptor immediately after its 256-byte appdesc.
// V1 wire format is little endian; fixed fields must be zero padded.
// This identifies a build, not its signer or hardware authenticity.
struct BoardImageIdentity {
  char magic[8];
  uint8_t schema;
  uint8_t role;
  uint16_t reserved;
  uint32_t flashBytes;
  uint32_t slotBytes;
  char board[12];
  char variant[24];
  uint8_t tail[8];
};
static_assert(sizeof(BoardImageIdentity)==64, "identity ABI");
static_assert(offsetof(BoardImageIdentity,flashBytes)==12, "identity ABI");
static_assert(offsetof(BoardImageIdentity,board)==20, "identity ABI");
static_assert(offsetof(BoardImageIdentity,variant)==32, "identity ABI");
constexpr uint8_t kIdentitySchema=1;
constexpr uint8_t kIdentityAppRole=1;
#if defined(ARDUINO_ARCH_ESP32)
const char* imageIdentityVariant();
#endif
}  // namespace uspmini
