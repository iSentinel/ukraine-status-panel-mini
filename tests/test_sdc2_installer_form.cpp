// The Wi-Fi form of the SDC2 installer (installer_sdc2/src/wifi_form.h): a
// name or password is taken whole or refused, never shortened.
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_form.cpp
#include <cstdio>
#include <string>

#include "../installer_sdc2/src/wifi_form.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Every byte as %XX, as a browser sends a name in Ukrainian.
static std::string coded(const std::string& text) {
  std::string out;
  char hex[4];
  for (unsigned char c : text) {
    std::snprintf(hex, sizeof(hex), "%%%02X", c);
    out += hex;
  }
  return out;
}

static WifiForm form;
static bool taken(const std::string& name, const std::string& password) {
  return !readWifiForm(("ssid=" + name + "&pass=" + password).c_str(), form);
}

static void names() {
  const std::string letter = "\xD0\x96";   // one letter, two bytes
  std::string name;
  for (int i = 0; i < 16; i++) name += letter;
  check("a name of 32 bytes is taken whole", taken(coded(name), "") && form.name == name);
  check("33 bytes are refused", !taken(coded(name + "x"), ""));
  check("34 bytes are refused", !taken(coded(name + letter), ""));
  check("33 plain characters are refused", !taken(std::string(33, 'a'), ""));
  check("no name is refused", !taken("", "") && readWifiForm("pass=12345678", form));
  check("a zero byte is refused", !taken("home%00", ""));
  check("a damaged % is refused", !taken("home%4", "") && !taken("home%", "") && !taken("home%zz", ""));
  check("+ is a space, %2B a plus", taken("my+net%2B", "") && form.name == std::string("my net+"));
}

static void passwords() {
  check("no password: an open network", taken("home", "") && !form.password[0]);
  check("7 characters are refused", !taken("home", "1234567"));
  check("8 characters are taken", taken("home", "12345678"));
  const std::string longest(64, 'f');
  check("64 characters are taken whole", taken("home", coded(longest)) && form.password == longest);
  check("65 characters are refused", !taken("home", longest + "f"));
  check("a missing password field is refused", readWifiForm("ssid=home", form));
  check("& and = inside are kept", taken("home", "a%26ssid%3Dbcd") && form.password == std::string("a&ssid=bcd"));
  check("the order of the fields does not matter",
        !readWifiForm("pass=12345678&ssid=home", form) && form.name == std::string("home"));
}

int main() {
  names();
  passwords();
  const std::string longest = "ssid=" + coded(std::string(32, 'n')) + "&pass=" + coded(std::string(64, 'p'));
  check("the longest form fits into the buffer", longest.size() < kFormBytes);
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
