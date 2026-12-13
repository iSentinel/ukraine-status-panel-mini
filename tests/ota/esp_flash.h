#pragma once
constexpr int ESP_OK = 0;
#ifdef USP_BOARD_PRO
constexpr uint32_t flashSize = 0x800000, slot = 0x220000;
#else
constexpr uint32_t flashSize = 0x400000, slot = 0x180000;
#endif
inline int esp_flash_get_physical_size(void*, uint32_t* v) {
  *v = mode == "flash" ? flashSize / 2 : flashSize;
  return ESP_OK;
}
inline int esp_flash_get_size(void*, uint32_t* v) {
  *v = flashSize;
  return ESP_OK;
}
