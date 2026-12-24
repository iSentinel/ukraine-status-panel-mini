#pragma once
// Host-only stand-in for the reset record of the ESP8266 SDK.
enum {
  REASON_DEFAULT_RST = 0, REASON_WDT_RST = 1, REASON_EXCEPTION_RST = 2,
  REASON_SOFT_WDT_RST = 3, REASON_EXT_SYS_RST = 6
};
struct rst_info { unsigned reason, epc1, excvaddr; };
