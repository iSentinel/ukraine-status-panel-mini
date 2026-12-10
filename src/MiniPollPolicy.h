#pragma once
#include <stdint.h>
namespace uspmini {
inline uint32_t retryDelay(int status, bool alert, bool ok) {
  if (status==403 || status==429) return 120000UL;
  if (alert) return ok ? 10000UL : 30000UL;
  return ok ? 900000UL : 60000UL;
}
inline uint16_t nextRx(uint16_t current, bool recordTooLarge) {
  if (!recordTooLarge) return current;
  return current<=4096 ? 8192 : 16384;
}
inline bool ageAcceptable(const char* value, uint32_t maxAge) {
  if (!value || !*value) return false;
  uint32_t age=0;
  for (; *value; ++value) {
    if (*value<'0' || *value>'9') return false;
    if (age>maxAge/10) return false;
    age=age*10+uint32_t(*value-'0');
    if (age>maxAge) return false;
  }
  return true;
}
}
