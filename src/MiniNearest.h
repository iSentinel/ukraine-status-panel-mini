#pragma once
// The nearest target: of the targets NEPTUN tracks at a known point, the
// one closest to the owner's place (the weather place), how far it is, on
// which side of the horizon, and whether it flies towards the place.
//
// Only arithmetic lives here, so it is tried on a computer
// (tests/test_regional_targets.cpp). The target list itself is read in
// MiniRegionalTargets.h.
#include <math.h>
#include <stdint.h>

namespace uspmini {
// A target farther away than this is not shown: it says little about the
// place, and the simple distance formula below is exact enough up to here.
constexpr float kNearestMaxKm=300.0f;
// A target "approaches" when its course differs from the straight line to
// the place by no more than this many degrees.
constexpr float kApproachDeg=45.0f;
constexpr float kDegToRad=0.01745329252f;   // one degree in radians
constexpr float kEarthKm=6371.0f;           // mean radius of the Earth

// A point on the map, in degrees. The default means "not set".
struct MapPoint {
  float lat=91, lon=181;
};

// The nearest target as the screen and the status page show it.
struct NearestTarget {
  uint8_t kind=0;          // one ThreatBits value (MiniThreat.h); 0: none is known
  uint16_t km=0;           // distance from the place, whole kilometres
  uint8_t side=0;          // where it is, seen from the place: see compassSide()
  bool approaching=false;  // its course leads towards the place
};
// One number that changes whenever anything of the target changes, so the
// screen knows when to draw it again. 0: no target.
inline uint32_t nearestKey(const NearestTarget& t) {
  if(!t.kind)return 0;
  return uint32_t(t.kind)|uint32_t(t.km)<<8|uint32_t(t.side)<<24|uint32_t(t.approaching)<<27;
}

// A number from its JSON text: "48.5", "-0.25", "42". False for anything
// else (null, true, a number written with an exponent such as 1e-7: no
// place or course on the map of Ukraine is written that way).
inline bool decimalNumber(const char* text,float& out) {
  const bool negative=*text=='-';
  if(negative)++text;
  if(*text<'0' || *text>'9')return false;
  float value=0,step=1;
  for(;*text>='0' && *text<='9';++text)value=value*10.0f+float(*text-'0');
  if(*text=='.')
    for(++text;*text>='0' && *text<='9';++text) {
      step*=0.1f;
      value+=float(*text-'0')*step;
    }
  if(*text)return false;   // an exponent, or not a number at all
  out=negative?-value:value;
  return true;
}

// True for a real place: on the map, and not 0,0 (which means "not set").
inline bool validPoint(const MapPoint& p) {
  return p.lat>=-90 && p.lat<=90 && p.lon>=-180 && p.lon<=180 && (p.lat!=0 || p.lon!=0);
}

// How far `to` is from `from` (kilometres) and in which direction (degrees
// clockwise from north, 0 up to 360). The map is taken as flat around the
// two points: for a few hundred kilometres the error is under one percent.
inline void distanceAndBearing(const MapPoint& from,const MapPoint& to,float& km,float& bearing) {
  const float north=(to.lat-from.lat)*kDegToRad*kEarthKm;
  const float east=(to.lon-from.lon)*kDegToRad*kEarthKm*
                   cosf((from.lat+to.lat)*0.5f*kDegToRad);
  km=sqrtf(north*north+east*east);
  bearing=atan2f(east,north)/kDegToRad;
  if(bearing<0)bearing+=360.0f;
}

// One of the eight sides of the horizon for a direction in degrees:
// 0 north, 1 north-east, 2 east, 3 south-east, 4 south, 5 south-west,
// 6 west, 7 north-west.
inline uint8_t compassSide(float bearing) {
  return uint8_t(int(bearing/45.0f+0.5f)&7);
}

// The angle between two directions, 0 to 180 degrees.
inline float courseGap(float a,float b) {
  const float gap=fmodf(fabsf(a-b),360.0f);
  return gap>180.0f?360.0f-gap:gap;
}

// A target of `kind` at `point`, seen from `home`. `course` is where it
// flies (degrees clockwise from north) and is used only with `hasCourse`.
// False when the target is not on the map or farther than kNearestMaxKm;
// `km` then is not set. Otherwise `out` describes it and `km` is its exact
// distance (to compare two targets).
inline bool describeTarget(const MapPoint& home,const MapPoint& point,uint8_t kind,
                           bool hasCourse,float course,NearestTarget& out,float& km) {
  if(!validPoint(home) || !validPoint(point))return false;
  float distance,bearing;
  distanceAndBearing(home,point,distance,bearing);
  if(distance>kNearestMaxKm)return false;
  km=distance;
  out.kind=kind;
  out.km=uint16_t(distance+0.5f);
  out.side=compassSide(bearing);
  // Flying towards the place means flying back along the bearing.
  out.approaching=hasCourse && courseGap(course,bearing+180.0f)<=kApproachDeg;
  return true;
}
}  // namespace uspmini
