// The MQTT settings test (tests/test_mqtt_settings.cpp) in a build without
// the "Home server" topic (-D USP_MINI_MQTT_WIDGETS=0, the NM-TV, C2 and
// SDC2 builds): a "widgetTopic" from another build is not kept and never
// written back.
//
// Build and run from the repository folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -Wall -Wextra -I src -I /tmp/aj743 tests/test_mqtt_settings_no_widgets.cpp -o /tmp/t && /tmp/t
#define USP_MINI_MQTT_WIDGETS 0
#include "test_mqtt_settings.cpp"
