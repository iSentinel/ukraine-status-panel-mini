#pragma once
#include <stdint.h>
#include <string.h>
namespace uspmini {
enum ThreatBits : uint8_t {
  Drone=1, Missile=2, Ballistic=4, Mig=8, Other=16,
  Bomb=32   // guided aerial bombs (КАБ); only the NEPTUN target list has them
};
enum class ThreatColor : uint8_t { General, Drones, Missiles, Ballistic };
inline uint8_t threatBits(const char* cause) {
  if (!cause) return Other;
  if (!strcmp(cause,"drone") || !strcmp(cause,"massive-drone")) return Drone;
  if (!strcmp(cause,"missile")) return Missile;
  if (!strcmp(cause,"missile-drone")) return Missile|Drone;
  if (!strcmp(cause,"ballistic")) return Ballistic;
  if (!strcmp(cause,"mig")) return Mig;
  return Other;
}
inline ThreatColor threatColor(uint8_t bits) {
  if (bits&Ballistic) return ThreatColor::Ballistic;
  if (bits&Missile) return ThreatColor::Missiles;
  if (bits&(Mig|Bomb|Other)) return ThreatColor::General;
  if (bits&Drone) return ThreatColor::Drones;
  return ThreatColor::General;
}
inline const char* threatName(uint8_t bits) {
  switch(threatColor(bits)) {
    case ThreatColor::Drones:return "drone";
    case ThreatColor::Missiles:return "missile";
    case ThreatColor::Ballistic:return "ballistic";
    default:return "unspecified";
  }
}
}
