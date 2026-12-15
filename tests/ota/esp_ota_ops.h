#pragma once
using esp_partition_t = uspmini::BoardPartition;
constexpr int ESP_PARTITION_TYPE_ANY = 255, ESP_PARTITION_SUBTYPE_ANY = 255;
constexpr int ESP_PARTITION_TYPE_APP = 0, ESP_PARTITION_SUBTYPE_APP_OTA_0 = 16;
constexpr int ESP_PARTITION_SUBTYPE_APP_OTA_1 = 17;
constexpr uint32_t fsAt = 0x10000 + 2 * slot;
static esp_partition_t parts[] = {
  {1,2,0x9000,0x5000,"nvs",false,false},
  {1,0,0xe000,0x2000,"otadata",false,false},
  {0,16,0x10000,slot,"app0",false,false},
  {0,17,0x10000+slot,slot,"app1",false,false},
  {1,130,fsAt,flashSize-fsAt,"spiffs",false,false},
};
inline int esp_partition_find(int,int,void*) {
  parts[0].size = mode == "nvs" ? 0x4000 : 0x5000;
  return 1;
}
inline auto esp_partition_get(int i) { return &parts[i-1]; }
inline int esp_partition_next(int i) { return i == 5 ? 0 : i+1; }
inline void esp_partition_iterator_release(int) {}
inline int esp_ota_get_app_partition_count() { return 2; }
inline auto esp_partition_find_first(int,int sub,void*) { return &parts[sub-14]; }
inline auto esp_ota_get_running_partition() { return &parts[2]; }
inline auto esp_ota_get_boot_partition() { return &parts[mode == "boot" ? 3 : 2]; }
inline auto esp_ota_get_next_update_partition(void*) {
  return &parts[mode == "layout" ? 2 : 3];
}
