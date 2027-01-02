#if defined(ARDUINO_ARCH_ESP32)
#include "config.h"
#include "BoardImageIdentity.h"

namespace uspmini {
#if defined(USP_BOARD_PRO)
constexpr uint32_t kIdentityFlash=0x800000;
constexpr uint32_t kIdentitySlot=0x220000;
#elif defined(USP_BOARD_RADAR360) || defined(USP_BOARD_AMOLED216) || \
      defined(USP_BOARD_MUMA154) || defined(USP_BOARD_STRIP349)
constexpr uint32_t kIdentityFlash=0x1000000;
constexpr uint32_t kIdentitySlot=0x500000;
#else
constexpr uint32_t kIdentityFlash=0x400000;
constexpr uint32_t kIdentitySlot=0x180000;
#endif
// The SDK's linker places this after esp_app_desc. The non-inlined status
// accessor keeps the section alive under section garbage collection.
__attribute__((used,section(".rodata_custom_desc"),aligned(4)))
const BoardImageIdentity kBoardIdentity={
  {'U','S','P','M','E','T','A','1'}, kIdentitySchema, kIdentityAppRole, 0,
  kIdentityFlash, kIdentitySlot, FW_BOARD, FW_VARIANT, {}
};
__attribute__((noinline)) const char* imageIdentityVariant() {
  return kBoardIdentity.variant;
}
}  // namespace uspmini
#endif
