#pragma once
#include "BoardPartitionPolicy.h"
#include <esp_flash.h>
#include <esp_ota_ops.h>

namespace uspmini {
// Read-only admission shared by the staging adapter and Web OTA.
inline bool exactLayout(const AppBoardPolicy& policy_) {
    BoardPartitionCheck check(policy_);
    auto it=esp_partition_find(ESP_PARTITION_TYPE_ANY,ESP_PARTITION_SUBTYPE_ANY,nullptr);
    while(it){
      const auto* p=esp_partition_get(it);
      if(!p || !check.add({uint8_t(p->type),uint8_t(p->subtype),
           p->address,p->size,p->label,p->encrypted,p->readonly})){
        esp_partition_iterator_release(it);
        return false;
      }
      it=esp_partition_next(it);
    }
    return check.complete();
  }
inline bool selectBoardTarget(const AppBoardPolicy& policy_,
                              const esp_partition_t*& running_,
                              const esp_partition_t*& target_){
    if(!validBoardPolicy(policy_))return false;
    uint32_t physical=0,configured=0;
    if(esp_flash_get_physical_size(nullptr,&physical)!=ESP_OK ||
       esp_flash_get_size(nullptr,&configured)!=ESP_OK ||
       physical!=policy_.flash || configured!=policy_.flash ||
       esp_ota_get_app_partition_count()!=2)return false;
    const auto* a=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,nullptr);
    const auto* b=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
    if(!a || !b || !exactLayout(policy_))return false;
    running_=esp_ota_get_running_partition();
    if((running_!=a && running_!=b) || esp_ota_get_boot_partition()!=running_)return false;
    target_=esp_ota_get_next_update_partition(nullptr);
    return target_==(running_==a?b:a);
  }
} // namespace uspmini
