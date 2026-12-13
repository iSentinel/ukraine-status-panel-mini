#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include "BoardImageStaging.h"
#include <esp_flash.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

namespace uspmini {
// Development-only adapter. No route, no activation, no implicit retry.
// Calling begin may erase the inactive app and invalidate its rollback data.
class BoardOtaEsp32 {
 public:
  explicit BoardOtaEsp32(const AppBoardPolicy& p):policy_(p){}
  BoardOtaEsp32(const BoardOtaEsp32&)=delete;
  BoardOtaEsp32& operator=(const BoardOtaEsp32&)=delete;
  ~BoardOtaEsp32(){abort();}

  bool begin(size_t bytes){
    if(open_ || target_ || bytes<kAppPrefixBytes+32 || policy_.slot<8192 ||
       bytes>policy_.slot-8192 || !selectTarget()) return false;
    // Erase sequentially; the staging state machine enforces exact length.
    if(esp_ota_begin(target_,OTA_WITH_SEQUENTIAL_WRITES,&handle_)!=ESP_OK)
      return false;
    open_=true;
    return true;
  }
  bool write(const uint8_t* p,size_t n){
    return open_ && sameBoot() && esp_ota_write(handle_,p,n)==ESP_OK;
  }
  bool finish(){
    if(!open_)return false;
    if(!sameBoot()){abort();return false;}
    open_=false;
    finished_=esp_ota_end(handle_)==ESP_OK;
    return finished_ && sameBoot();
  }
  void abort(){
    if(open_){esp_ota_abort(handle_);open_=false;}
    finished_=false;
  }
  bool verifyReadback(size_t bytes,const uint8_t* digest){
    if(!finished_ || !digest || !sameBoot() || bytes>target_->size)return false;
    uint8_t actual[32];
    if(!hashPartition(bytes,actual))return false;
    uint8_t diff=0;
    for(unsigned i=0;i<32;++i)diff|=actual[i]^digest[i];
    return diff==0 && sameBoot();
  }

 private:
  bool sameBoot() const {
    return running_ && esp_ota_get_running_partition()==running_ &&
           esp_ota_get_boot_partition()==running_;
  }
  static bool at(const esp_partition_t* p,uint32_t off,uint32_t size){
    return p && p->address==off && p->size==size;
  }
  bool selectTarget(){
    uint32_t physical=0,configured=0;
    if(esp_flash_get_physical_size(nullptr,&physical)!=ESP_OK ||
       esp_flash_get_size(nullptr,&configured)!=ESP_OK ||
       physical!=policy_.flash || configured!=policy_.flash ||
       esp_ota_get_app_partition_count()!=2)return false;
    const auto* a=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,nullptr);
    const auto* b=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,nullptr);
    const auto* fs=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,nullptr);
    const auto* ota=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,nullptr);
    const uint32_t fsAt=0x10000+2*policy_.slot;
    if(fsAt>=policy_.flash || !at(a,0x10000,policy_.slot) ||
       !at(b,0x10000+policy_.slot,policy_.slot) ||
       !at(fs,fsAt,policy_.flash-fsAt) || !at(ota,0xe000,0x2000))return false;
    running_=esp_ota_get_running_partition();
    if((running_!=a && running_!=b) || !sameBoot())return false;
    target_=esp_ota_get_next_update_partition(nullptr);
    return target_==(running_==a?b:a);
  }
  bool hashPartition(size_t bytes,uint8_t* out) const {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok=mbedtls_sha256_starts(&ctx,0)==0;
    uint8_t buf[256];
    for(size_t off=0;ok && off<bytes;){
      const size_t n=bytes-off<sizeof(buf)?bytes-off:sizeof(buf);
      ok=esp_partition_read(target_,off,buf,n)==ESP_OK &&
         mbedtls_sha256_update(&ctx,buf,n)==0;
      off+=n;
    }
    if(ok)ok=mbedtls_sha256_finish(&ctx,out)==0;
    mbedtls_sha256_free(&ctx);
    return ok;
  }
  AppBoardPolicy policy_;
  const esp_partition_t* running_=nullptr;
  const esp_partition_t* target_=nullptr;
  esp_ota_handle_t handle_=0;
  bool open_=false,finished_=false;
};
} // namespace uspmini
#endif
