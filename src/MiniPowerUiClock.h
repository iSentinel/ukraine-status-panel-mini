#pragma once
#include "MiniPowerUiModel.h"
namespace uspmini {
struct PowerClockFields {
  Civil date{};
  int secondOfDay=-1;
};
inline PowerClockFields powerClockFields(int64_t epoch,bool valid) {
  if(!valid||!powerEpochValid(epoch))return {};
  // Valid UTC epoch plus at most 10800 seconds fits uint32_t.
  const uint32_t local=uint32_t(epoch)+uint32_t(kyivOffset(epoch))*60u;
  return {civilAt(local),int(local%86400u)};
}
}
