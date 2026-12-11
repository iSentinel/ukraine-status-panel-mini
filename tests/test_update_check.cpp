// Tries the version rules of the panel's update check (src/MiniUpdateCheck.h)
// on a computer.
//
// Needs the one-file ArduinoJson 7.4.3 (ArduinoJson.h from its GitHub
// release page) in a folder of your choice. Build and run from the
// repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I <ArduinoJson folder> tests/test_update_check.cpp -o /tmp/test_update
//   /tmp/test_update
//
// Checks that only versions of exactly three numbers are accepted, that
// versions compare number by number, and that latest.json offers a newer
// version of the panel's own build only (never the other board's file).
#include <cstdio>
#include "MiniUpdateCheck.h"

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-44s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// The version that latest.json `text` offers to a panel running `current`
// with the build name `variant` (FW_VARIANT).
static bool offer(const char* text, const char* current, char (&out)[uspmini::kUpdateVersionMax],
                  const char* variant = "esp8266") {
  JsonDocument doc;
  if (deserializeJson(doc, text)) return false;
  return uspmini::newerFirmware(doc.as<JsonVariantConst>(), variant, current, out);
}

int main() {
  using uspmini::plainVersion;
  using uspmini::compareVersions;
  int failed = 0;
  for (const char* good : {"0.4.2", "0.10.12", "999.999.999", "1.0.0"})
    failed += check(good, plainVersion(good));
  for (const char* bad : {"", ".", "1..2", "1.2.", "1.2", "1.2.3.4", "01.2.3",
                          "1.2.3a", "1000.0.0", "-1.2.3", " 1.2.3"})
    failed += check(bad[0] ? bad : "(empty)", !plainVersion(bad));
  failed += check("0.4.10 newer than 0.4.9", compareVersions("0.4.10", "0.4.9") == 1);
  failed += check("0.4.2 older than 0.5.0", compareVersions("0.4.2", "0.5.0") == -1);
  failed += check("0.4.4 same as 0.4.4", compareVersions("0.4.4", "0.4.4") == 0);
  char out[uspmini::kUpdateVersionMax];
  const char* list = "{\"version\":\"0.4.5\",\"files\":{\"esp8266\":{\"name\":\"usp-mini-0.4.5-shelly.bin\",\"sha256\":\"ab\"}}}";
  failed += check("newer own build offered", offer(list, "0.4.4", out) && !strcmp(out, "0.4.5"));
  failed += check("same version not offered", offer(list, "0.4.5", out) && !out[0]);
  failed += check("test build: nothing offered", offer(list, "dev-56", out) && !out[0]);
  failed += check("bad version in the list refused", !offer("{\"version\":\"0.4.\"}", "0.4.4", out));
  failed += check("no file for this build: nothing", offer("{\"version\":\"0.5.0\",\"files\":{}}", "0.4.4", out) && !out[0]);
  // The two boards never take each other's file.
  const char* sdc2 = "{\"version\":\"0.5.0\",\"files\":{\"sdc2\":{\"name\":\"usp-mini-0.5.0-sdc2-shelly.bin\",\"sha256\":\"ab\"}}}";
  failed += check("SDC2 file not offered to ESP8266", offer(sdc2, "0.4.5", out) && !out[0]);
  failed += check("SDC2 file offered to SDC2", offer(sdc2, "0.4.5", out, "sdc2") && !strcmp(out, "0.5.0"));
  failed += check("ESP8266 file not offered to SDC2", offer(list, "0.4.4", out, "sdc2") && !out[0]);
  return failed;
}
