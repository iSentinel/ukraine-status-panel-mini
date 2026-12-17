// The settings host test (tests/test_settings.cpp) in a build without the
// home server screen (-D USP_MINI_WIDGETS=0, the full SDC2, C2 and NM-TV
// builds). Every check runs again; widgetScreen() then proves that the
// screen stays chosen in the settings file and is left out only while the
// panel runs.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_no_widgets.cpp -o /tmp/t && /tmp/t
#define USP_MINI_WIDGETS 0
#include "test_settings.cpp"
