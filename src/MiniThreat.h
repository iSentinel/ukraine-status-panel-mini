#pragma once
#include <stdint.h>
#include <string.h>
namespace uspmini {
enum ThreatBits : uint8_t {
  Drone=1, Missile=2, Ballistic=4, Mig=8, Other=16,
  Bomb=32   // guided aerial bombs (КАБ); only the NEPTUN target list has them
};
enum class ThreatColor : uint8_t { General, Drones, Missiles, Ballistic };
// Kinds of threats, the most dangerous first.
constexpr int kThreatKinds=6;
constexpr uint8_t kAllThreats=(1<<kThreatKinds)-1;   // the bits of all kinds
/** The kind (one bit) at the place `rank`: 0 is the most dangerous. Written
 *  as tests, because a table would take RAM on the ESP8266. */
constexpr uint8_t threatAt(int rank) {
  return rank==0?Ballistic:rank==1?Missile:rank==2?Bomb:rank==3?Mig:rank==4?Drone:Other;
}
/** Place of a kind (one bit) in this order. */
inline int threatRank(uint8_t kind) {
  int rank=0;
  while(rank<kThreatKinds-1&&threatAt(rank)!=kind)++rank;
  return rank;
}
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
