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
// An entry for the panel's build must have the exact file name, a 64-digit
// SHA-256 and a whole size its board takes; otherwise the list is invalid.
// Also reads firmware/latest.json, so run it from the repository folder.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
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

// True when firmware/latest.json of the repository is valid for
// each build it lists, read from the folder the test runs in.
static bool releaseListValid() {
  std::ifstream in("firmware/latest.json");
  const std::string text((std::istreambuf_iterator<char>(in)), {});
  JsonDocument doc;
  if (text.empty() || deserializeJson(doc, text)) return false;
  char out[uspmini::kUpdateVersionMax];
  for (JsonPairConst build : doc["files"].as<JsonObjectConst>())
    if (!uspmini::newerFirmware(doc.as<JsonVariantConst>(), build.key().c_str(), "0.0.1", out) || !out[0])
      return false;
  return true;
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
  const std::string sha(64, 'a');
  // A latest.json with one entry for `variant` (name, sha256 and size as given).
  auto list = [&](const char* version, const char* variant, const std::string& name,
                  const std::string& sum, const char* size) {
    return std::string("{\"version\":\"") + version + "\",\"files\":{\"" + variant +
           "\":{\"name\":\"" + name + "\",\"sha256\":\"" + sum + "\",\"size\":" + size + "}}}";
  };
  const std::string own = list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", sha, "807472");
  failed += check("newer own build offered", offer(own.c_str(), "0.4.4", out) && !strcmp(out, "0.4.5"));
  failed += check("same version not offered", offer(own.c_str(), "0.4.5", out) && !out[0]);
  failed += check("test build: nothing offered", offer(own.c_str(), "dev-56", out) && !out[0]);
  failed += check("bad version in the list refused", !offer("{\"version\":\"0.4.\"}", "0.4.4", out));
  failed += check("no files object refused", !offer("{\"version\":\"0.5.0\"}", "0.4.4", out));
  failed += check("no file for this build: nothing", offer("{\"version\":\"0.5.0\",\"files\":{}}", "0.4.4", out) && !out[0]);
  // A broken entry for the panel's own build makes the list invalid.
  const char* shortSum = "ab";
  failed += check("short SHA-256 refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", shortSum, "807472").c_str(), "0.4.4", out));
  failed += check("capital SHA-256 refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", std::string(64, 'A'), "807472").c_str(), "0.4.4", out));
  failed += check("name of another build refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5.bin", sha, "807472").c_str(), "0.4.4", out));
  failed += check("name of another version refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.4-shelly.bin", sha, "807472").c_str(), "0.4.4", out));
  failed += check("size as text refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", sha, "\"807472\"").c_str(), "0.4.4", out));
  failed += check("size 0 refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", sha, "0").c_str(), "0.4.4", out));
  failed += check("too big for the board refused",
      !offer(list("0.4.5", "esp8266", "usp-mini-0.4.5-shelly.bin", sha, "1044465").c_str(), "0.4.4", out));
  failed += check("SDC2 size fits SDC2",
      offer(list("0.5.0", "sdc2", "usp-mini-0.5.0-sdc2-shelly.bin", sha, "1456160").c_str(), "0.4.5", out, "sdc2") &&
      !strcmp(out, "0.5.0"));
  // The 0.4.2 full build is offered the Shelly file.
  failed += check("former full build gets -shelly",
      offer(list("0.5.0", "esp8266-full", "usp-mini-0.5.0-shelly.bin", sha, "810704").c_str(), "0.4.2", out,
            "esp8266-full") && !strcmp(out, "0.5.0"));
  // The two boards never take each other's file.
  const std::string sdc2 = list("0.5.0", "sdc2", "usp-mini-0.5.0-sdc2-shelly.bin", sha, "1456160");
  failed += check("SDC2 file not offered to ESP8266", offer(sdc2.c_str(), "0.4.5", out) && !out[0]);
  failed += check("SDC2 file offered to SDC2", offer(sdc2.c_str(), "0.4.5", out, "sdc2") && !strcmp(out, "0.5.0"));
  failed += check("ESP8266 file not offered to SDC2", offer(own.c_str(), "0.4.4", out, "sdc2") && !out[0]);
  failed += check("ESP8266 name under SDC2 refused",
      !offer(list("0.5.0", "sdc2", "usp-mini-0.5.0-shelly.bin", sha, "810704").c_str(), "0.4.5", out, "sdc2"));
  // The boards added in 0.6.0: their own file only, within their slot.
  failed += check("C2 file offered to C2",
      offer(list("0.6.0", "c2-noshelly", "usp-mini-0.6.0-c2.bin", sha, "1456160").c_str(), "0.5.4", out,
            "c2-noshelly") && !strcmp(out, "0.6.0"));
  failed += check("SDC2 name under C2 refused",
      !offer(list("0.6.0", "c2", "usp-mini-0.6.0-sdc2-shelly.bin", sha, "1456160").c_str(), "0.5.4", out, "c2"));
  failed += check("Pro size fits Pro",
      offer(list("0.6.0", "pro", "usp-mini-0.6.0-pro-shelly.bin", sha, "2000000").c_str(), "0.5.4", out, "pro") &&
      !strcmp(out, "0.6.0"));
  failed += check("NM-TV size above its slot refused",
      !offer(list("0.6.0", "nmtv", "usp-mini-0.6.0-nmtv-shelly.bin", sha, "2000000").c_str(), "0.5.4", out,
             "nmtv"));
  // The real list of the 0.5.0 release is valid for every build in it.
  failed += check("latest.json of 0.5.0 valid", releaseListValid());
  return failed;
}
