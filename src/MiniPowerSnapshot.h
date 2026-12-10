#pragma once
#include "MiniPowerPlan.h"
#include "MiniPowerCalendar.h"
namespace uspmini {
struct PowerSummary { uint32_t rev=0; int64_t at=0; bool real=false; uint32_t nanos=0; };
struct PowerSnapshot {
  PowerDay today,tomorrow;
  uint32_t rev=0;
  int64_t snapshotAt=0,operatorAt=0;
  bool fresh=false,matchingSummary=false,reportedPlan=false;
  uint32_t snapshotNanos=0;
};
}
