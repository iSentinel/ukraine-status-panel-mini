// The screen code (src/MiniMode.h) in a build without messages over MQTT:
// it must compile, and the news of an update (src/MiniNews.h) must still be
// there. Such a build is made with -D USP_MINI_MQTT_WIDGETS=0.
#define USP_MINI_MQTT_WIDGETS 0
#include "MiniMode.h"

static_assert(!USP_MINI_MQTT_WIDGETS, "this test needs the part switched off");

int main() {
  // Only the types are checked: the code behind them needs the whole panel.
  bool (MiniMode::*open)() const = &MiniMode::newsOpen;
  return open ? 0 : 1;
}
