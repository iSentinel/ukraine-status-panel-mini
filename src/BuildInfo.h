// BuildInfo.h — the version label the firmware shows.
//
// FW_VERSION (config.h) is the release number. A build may add a suffix to
// the shown label with a build flag (platformio.ini or PLATFORMIO_BUILD_FLAGS):
//
//   -D FW_VERSION_SUFFIX=\"-test\"   FW_VERSION_FULL is "0.3.2-test"
#pragma once
#ifndef FW_VERSION
#include "config.h"
#endif

#ifndef FW_VERSION_SUFFIX
#define FW_VERSION_SUFFIX ""
#endif

// The label to show people: the status reply, the serial line, the boot
// screen and the mDNS record. It is for display only. Where the release
// number is compared or stored (the crash record's 16 byte field) use
// FW_VERSION.
#define FW_VERSION_FULL FW_VERSION FW_VERSION_SUFFIX
