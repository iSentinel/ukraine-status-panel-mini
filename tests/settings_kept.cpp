// A panel with the settings file `argv[1]`. argv[2] is what happens to it:
//   save    the owner changes the brightness on the page;
//   reset   factory reset;
//   new     it has no file yet and starts for the first time;
//   NUMBER  as "save", but at first the old file cannot be read: it does
//           not open (0), or its text ends after so many bytes. That save
//           must fail and change nothing; the next one works.
// Prints the file the panel leaves. Built and run by
// tests/test_settings_kept.py.
#include <cstdio>
#include <cstdlib>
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

// True when a save fails while the old file cannot be read, and leaves it
// as it was.
static bool refusesWhenUnreadable(const Settings& s, size_t readable) {
  const auto before = LittleFS.files;
  LittleFS.badPath = "/config.json";
  LittleFS.badAfter = readable;
  const bool saved = saveSettings(s);
  LittleFS.badPath = "";
  return !saved && LittleFS.files == before;
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string what = argv[2];
  if (what != "new") {
    std::ifstream input(argv[1]);
    LittleFS.files["/usp-mini"] = "USP Mini\n";
    LittleFS.files["/config.json"] = std::string(std::istreambuf_iterator<char>(input), {});
  }
  settingsBegin();
  Settings s;
  if (!loadSettings(s)) return 3;
  s.brightness = 41;
  if (isdigit(what[0]) && !refusesWhenUnreadable(s, std::strtoul(argv[2], nullptr, 10))) return 4;
  if (!(what == "reset" ? factoryReset(s) : saveSettings(s))) return 5;
  std::fputs(LittleFS.files["/config.json"].c_str(), stdout);
  return 0;
}
