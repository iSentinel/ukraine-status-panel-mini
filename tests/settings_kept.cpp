// A panel with the settings file `argv[1]`: the owner changes the
// brightness on the page, or resets the panel to factory settings (argv[2]
// is "reset"). Prints the file the panel leaves.
// Built and run by tests/test_settings_kept.py.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "Settings.cpp"

// The objects the Arduino core gives to the firmware.
HostSerial Serial;
HostEsp ESP;
HostWiFi WiFi;
HostUpdate Update;
HostMdns MDNS;
HostFs LittleFS;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  std::ifstream input(argv[1]);
  LittleFS.files["/usp-mini"] = "USP Mini\n";
  LittleFS.files["/config.json"] =
      std::string(std::istreambuf_iterator<char>(input), {});
  settingsBegin();
  Settings s;
  if (!loadSettings(s)) return 3;
  const bool reset = argc > 2 && !std::strcmp(argv[2], "reset");
  s.brightness = 41;
  if (!(reset ? factoryReset(s) : saveSettings(s))) return 4;
  std::fputs(LittleFS.files["/config.json"].c_str(), stdout);
  return 0;
}
