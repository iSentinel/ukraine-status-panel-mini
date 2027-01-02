#pragma once
// Host-only stand-in: Platform.h names these, the settings test never calls them.
#include <Arduino.h>
enum { ENC_TYPE_NONE = 7, WIFI_PHY_MODE_11N = 3, WIFI_NONE_SLEEP = 0, STATION_IF = 0,
       WIFI_OFF = 0, WIFI_STA = 1 };
struct HostWiFi {
  bool hostname(const char*) { return true; }
  int encryptionType(int) { return ENC_TYPE_NONE; }
  void setPhyMode(int) {}
  void setOutputPower(float) {}
  void setSleepMode(int) {}
  void persistent(bool) {}
  bool mode(int) { return true; }
  int channel() { return 6; }
};
extern HostWiFi WiFi;
struct WiFiClient {};
namespace BearSSL { struct Session {}; }
inline bool wifi_get_macaddr(int, uint8_t*) { return false; }
struct HostUpdate { String getErrorString() { return ""; } };
extern HostUpdate Update;
