// Host-only stand-in for the core of the ESP8266: tells about every change of
// a connection.
#pragma once
#include <functional>
#include "lwip/netif.h"

struct LwipIntf {
  static bool statusChangeCB(std::function<void(netif*)> call);
};
