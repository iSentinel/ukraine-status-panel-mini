#pragma once
// Every build that can be offered as an update.
// Made by tools/build_names.py. Do not edit by hand: change the list
// there and run the tool again (a host test checks this).
#include <stdint.h>

namespace uspmini {
// One build: its name in the update list (FW_VARIANT), the end of its file
// name after "usp-mini-<version>", and the largest file its board takes.
struct UpdateBuild {
  const char* variant;
  const char* suffix;
  uint32_t maxSize;
};

inline constexpr UpdateBuild kUpdateBuilds[] = {
    {"esp8266-noshelly", "", 1044464},
    {"esp8266", "-shelly", 1044464},
    {"esp8266-nopower", "-nopower", 1044464},
    {"esp8266-full", "-shelly", 1044464},
#ifndef ARDUINO_ARCH_ESP8266
    // Left out of the ESP8266 builds: there this table takes scarce
    // memory (a few hundred bytes for these rows), and a panel only ever
    // looks up its own build name.
    {"sdc2-noshelly", "-sdc2", 1572864},
    {"sdc2", "-sdc2-shelly", 1572864},
    {"sdc2-nopower", "-sdc2-nopower", 1572864},
    {"c2-noshelly", "-c2", 1572864},
    {"c2", "-c2-shelly", 1572864},
    {"c2-nopower", "-c2-nopower", 1572864},
    {"nmtv-noshelly", "-nmtv", 1572864},
    {"nmtv", "-nmtv-shelly", 1572864},
    {"nmtv-nopower", "-nmtv-nopower", 1572864},
    {"pro-noshelly", "-pro", 2228224},
    {"pro", "-pro-shelly", 2228224},
    {"pro-nopower", "-pro-nopower", 2228224},
#endif
};
}  // namespace uspmini
