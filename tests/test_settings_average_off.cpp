// Host test of the panel settings (src/Settings.cpp) in a build without
// the row "Average" of the fuel screen, as the full SDC2 and C2 builds
// (-D USP_MINI_FUEL_AVERAGE=0 in platformio.ini). It runs every check of
// tests/test_settings.cpp; fuelAverageChoice() there shows that such a
// build still keeps the saved row.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_average_off.cpp -o /tmp/t && /tmp/t
#define USP_MINI_FUEL_AVERAGE 0
#include "test_settings.cpp"
