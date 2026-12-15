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
// Test versions ("0.6.1-dev3"): their shape, their order (a release is newer
// than its test builds, "dev14" is newer than "dev3"), and that only a test
// list may offer them.
// Also reads the release lists (firmware/latest*.json) and the test lists
// (firmware/beta-*.json), so run it from the repository folder.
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
// with the build name `variant` (FW_VARIANT). With `beta` the text is read
// as a test list.
static bool offer(const char* text, const char* current, char (&out)[uspmini::kUpdateVersionMax],
                  const char* variant = "esp8266", bool beta = false) {
  JsonDocument doc;
  if (deserializeJson(doc, text)) return false;
  return uspmini::newerFirmware(doc.as<JsonVariantConst>(), variant, current, out, beta);
}

// A list with one entry for `variant` (name, sha256 and size as given).
static std::string list(const char* version, const char* variant, const std::string& name,
                        const std::string& sum, const char* size) {
  return std::string("{\"version\":\"") + version + "\",\"files\":{\"" + variant +
         "\":{\"name\":\"" + name + "\",\"sha256\":\"" + sum + "\",\"size\":" + size + "}}}";
}

// Read a list file of the repository into `doc`, from the folder the test
// runs in. False when the file is missing or is not JSON.
static bool readList(const std::string& path, JsonDocument& doc) {
  std::ifstream in(path);
  const std::string text((std::istreambuf_iterator<char>(in)), {});
  return !text.empty() && !deserializeJson(doc, text);
}

// True when the list in `doc` is valid for each build it has and offers
// its version to a panel running 0.0.1.
static bool listValid(const JsonDocument& doc, bool beta) {
  char out[uspmini::kUpdateVersionMax];
  for (JsonPairConst build : doc["files"].as<JsonObjectConst>())
    if (!uspmini::newerFirmware(doc.as<JsonVariantConst>(), build.key().c_str(), "0.0.1", out, beta) ||
        !out[0])
      return false;
  return true;
}

// True when firmware/latest.json of the repository is valid for
// each build it lists.
static bool releaseListValid() {
  JsonDocument doc;
  return readList("firmware/latest.json", doc) && listValid(doc, false);
}

// True when `doc` lists at least one build and only builds of `board`
// (the part of a build name before the first "-").
static bool onlyBoard(const JsonDocument& doc, const std::string& board) {
  bool any = false;
  for (JsonPairConst build : doc["files"].as<JsonObjectConst>()) {
    const std::string name = build.key().c_str();
    if (name.substr(0, name.find('-')) != board) return false;
    any = true;
  }
  return any;
}

// True when every released board has a test list (firmware/beta-<board>.json)
// that is valid, has builds of that board only and is not older than the
// board's release list: a tester is never offered less than everybody else.
// The release list of a board is latest.json for the ESP8266 and SDC2 and
// latest-<board>.json for the newer boards (USP_UPDATE_LIST); a board
// without one is not released yet and needs no test list.
static bool betaListsValid() {
  int checked = 0;
  for (const std::string board : {"esp8266", "sdc2", "c2", "nmtv", "pro"}) {
    const bool shared = board == "esp8266" || board == "sdc2";
    JsonDocument release, beta;
    if (!readList(shared ? "firmware/latest.json" : "firmware/latest-" + board + ".json", release)) {
      if (shared) return false;
      continue;
    }
    if (!readList("firmware/beta-" + board + ".json", beta) || !listValid(beta, true)) return false;
    if (!onlyBoard(beta, board)) return false;
    if (uspmini::compareVersions(beta["version"] | "", release["version"] | "") < 0) return false;
    ++checked;
  }
  return checked >= 2;
}

// The shape of a test version and the order of versions with labels.
static int testVersions() {
  using uspmini::compareVersions;
  using uspmini::plainVersion;
  using uspmini::testVersion;
  int failed = 0;
  for (const char* good : {"0.6.1-dev3", "0.6.0-dev14-pr19", "0.6.1-rc1", "1.0.0-beta.2", "0.6.1-7"})
    failed += check(good, testVersion(good) && !plainVersion(good));
  for (const char* bad : {"0.6.1", "0.6.1-", "0.6.1-Dev3", "0.6.1--x", "0.6.1-.x", "0.6.1-dev_3",
                          "0.6.1 -dev3", "0.6.1-dev3 ", "dev-56", "0.6-dev3", "-dev3", ""})
    failed += check(bad[0] ? bad : "(empty)", !testVersion(bad));
  failed += check("release newer than its test build", compareVersions("0.6.1", "0.6.1-dev3") == 1);
  failed += check("test build older than its release", compareVersions("0.6.1-dev3", "0.6.1") == -1);
  failed += check("dev14 newer than dev3", compareVersions("0.6.1-dev14", "0.6.1-dev3") == 1);
  failed += check("dev3 older than dev14", compareVersions("0.6.1-dev3", "0.6.1-dev14") == -1);
  failed += check("numbers decide before the label", compareVersions("0.6.2-dev1", "0.6.1") == 1);
  failed += check("rc1 newer than dev14", compareVersions("0.6.1-rc1", "0.6.1-dev14") == 1);
  failed += check("a longer label is newer", compareVersions("0.6.0-dev14-pr19", "0.6.0-dev14") == 1);
  failed += check("same test version", compareVersions("0.6.1-dev3", "0.6.1-dev3") == 0);
  failed += check("dev03 same as dev3", compareVersions("0.6.1-dev03", "0.6.1-dev3") == 0);
  return failed;
}

// What a release list and a test list offer to releases and test builds.
static int testOffers() {
  int failed = 0;
  char out[uspmini::kUpdateVersionMax];
  const std::string sha(64, 'a');
  const std::string beta = list("0.6.1-dev3", "esp8266", "usp-mini-0.6.1-dev3-shelly.bin", sha, "807472");
  const std::string release = list("0.6.1", "esp8266", "usp-mini-0.6.1-shelly.bin", sha, "807472");
  auto offered = [&](const std::string& text, const char* current, bool testList, const char* expected) {
    return offer(text.c_str(), current, out, "esp8266", testList) && !strcmp(out, expected);
  };
  failed += check("test build offered to a release", offered(beta, "0.6.0", true, "0.6.1-dev3"));
  failed += check("test version in a release list refused", !offer(beta.c_str(), "0.6.0", out));
  failed += check("test build not offered to its release", offered(beta, "0.6.1", true, ""));
  failed += check("same test build not offered", offered(beta, "0.6.1-dev3", true, ""));
  failed += check("older test build not offered", offered(beta, "0.6.1-dev4", true, ""));
  failed += check("newer test build offered", offered(beta, "0.6.1-dev2", true, "0.6.1-dev3"));
  failed += check("release offered to its test build", offered(release, "0.6.1-dev3", false, "0.6.1"));
  failed += check("release in a test list offered", offered(release, "0.6.1-dev3", true, "0.6.1"));
  failed += check("private build: nothing offered", offered(beta, "dev-56", true, ""));
  failed += check("name without the label refused",
      !offer(list("0.6.1-dev3", "esp8266", "usp-mini-0.6.1-shelly.bin", sha, "807472").c_str(), "0.6.0", out,
             "esp8266", true));
  // The longest version (20 characters) with the longest file name fits.
  const char* longest = "999.999.999-dev12345";
  failed += check("version of 20 characters offered",
      offer(list(longest, "nmtv-nopower", std::string("usp-mini-") + longest + "-nmtv-nopower.bin", sha,
                 "1456160").c_str(), "0.6.0", out, "nmtv-nopower", true) && !strcmp(out, longest));
  const char* tooLong = "999.999.999-dev123456";
  failed += check("version of 21 characters refused",
      !offer(list(tooLong, "esp8266", std::string("usp-mini-") + tooLong + "-shelly.bin", sha, "807472").c_str(),
             "0.6.0", out, "esp8266", true));
  return failed;
}

// The address of the test list of each board.
static int testListUrl() {
  int failed = 0;
  char url[uspmini::kUpdateUrlSize];
  const std::string folder = "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/main/firmware/";
  auto made = [&](const char* variant, const char* file) {
    return uspmini::betaListUrl(variant, url, sizeof(url)) && url == folder + file;
  };
  failed += check("test list of the ESP8266", made("esp8266", "beta-esp8266.json"));
  failed += check("test list of the SDC2", made("sdc2-noshelly", "beta-sdc2.json"));
  failed += check("test list of the NM-TV-154", made("nmtv-nopower", "beta-nmtv.json"));
  failed += check("no board name refused", !uspmini::betaListUrl("", url, sizeof(url)) &&
                                           !uspmini::betaListUrl("-x", url, sizeof(url)));
  char small[40];
  failed += check("small buffer refused", !uspmini::betaListUrl("esp8266", small, sizeof(small)));
  return failed;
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
  failed += testVersions();
  failed += testOffers();
  failed += testListUrl();
  failed += check("test lists valid, not older than release", betaListsValid());
  return failed;
}
