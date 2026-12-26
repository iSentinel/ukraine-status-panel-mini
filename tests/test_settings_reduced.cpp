// The settings host test (tests/test_settings.cpp) in a build without the
// screens a build can leave out: the home server screen
// (-D USP_MINI_WIDGETS=0, as in the full C2 and NM-TV builds), the
// Formula 1 screen (-D USP_MINI_SPORTS=0, as in the main SDC2 and C2
// builds) and the power and SvitloBot screens (-D USP_MINI_POWER=0, as in
// the _nopower builds), and also without the owner's wishes for the
// rotation (-D USP_MINI_SMART_ROTATION=0), the screens the owner builds
// (-D USP_MINI_OWN_SCREENS=0) and the colour themes
// (-D USP_MINI_THEMES=0). No real build turns off all of them; one binary
// checks all the rules.
// Every check runs again; the optional screen checks then prove that the
// screens stay chosen in the settings file and are left out only while
// the panel runs. tools/run_host_tests.py also hands one settings file
// from the full test to this one and back (fileStep in test_settings.cpp).
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_reduced.cpp -o /tmp/t && /tmp/t
#define USP_MINI_WIDGETS 0
#define USP_MINI_SPORTS 0
#define USP_MINI_POWER 0
#define USP_MINI_SMART_ROTATION 0
#define USP_MINI_OWN_SCREENS 0
#define USP_MINI_THEMES 0
#define USP_MINI_SAVING 0
#include "test_settings.cpp"
