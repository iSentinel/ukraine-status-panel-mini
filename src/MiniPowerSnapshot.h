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
  // Emergency outages: the operator switched the hourly plan off for this
  // group ("plan_status":"emergency" or "class":"emergency"). restoreAt is the expected return of power
  // (UTC seconds), 0 when the server gives none.
  int64_t restoreAt=0;
  bool emergency=false;
  // The operator has not published the plan of today yet
  // ("plan_status":"waiting", or the backup source says so).
  bool waiting=false;
  // The plan came from the backup source (MiniPowerBackup.h).
  bool backup=false;
  // When the file of the backup source last changed (UTC seconds); 0 when
  // that is not known or the plan is not a backup one.
  uint32_t changedAt=0;
};
}
