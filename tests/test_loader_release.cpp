// Which file the loader downloads (src/loader/LoaderRelease.h): the full
// ESP8266 build of the list of the latest release, and nothing when the
// list is odd. The first check reads the real list, firmware/latest.json.
//
// Build: g++ -std=c++17 -I src -I <ArduinoJson> tests/test_loader_release.cpp
// Run it from the repository folder.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

#include "loader/LoaderRelease.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static const uint32_t kRoom = 0xFF000;   // as in LoaderConfig.h
static const char kSha[] = "694edbabb1544763e7f9fe6c7d3e7a9f7fbc4a4e9370fd81d22f767db3663730";

// Reads a list with these values for our build.
static bool reads(const std::string& version, const std::string& name, const std::string& size,
                  const std::string& sha, loader::Release& out) {
  const std::string text = "{\"version\":\"" + version + "\",\"files\":{\"esp8266\":{\"name\":\"" +
                           name + "\",\"size\":" + size + ",\"sha256\":\"" + sha + "\"}}}";
  JsonDocument list;
  return !deserializeJson(list, text) && loader::readRelease(list, kRoom, out);
}

static void checkRealList() {
  std::ifstream file("firmware/latest.json");
  std::stringstream text;
  text << file.rdbuf();
  check("the real list is within the limit of the loader",
        !text.str().empty() && text.str().size() <= size_t(loader::kListMax));
  JsonDocument list;
  loader::Release release{};
  check("the real list is read", !deserializeJson(list, text.str()) && loader::readRelease(list, kRoom, release));
  const std::string version = release.version;
  check("the build with Shelly is chosen",
        release.url == std::string(LOADER_FOLDER) + version + "/usp-mini-" + version + "-shelly.bin");
}

int main() {
  checkRealList();
  loader::Release out{};
  const std::string name = "usp-mini-0.6.1-shelly.bin";
  check("a good list", reads("0.6.1", name, "891088", kSha, out) && out.size == 891088);
  check("a file of exactly the room fits", reads("0.6.1", name, "1044480", kSha, out));
  check("a larger file is refused", !reads("0.6.1", name, "1044481", kSha, out));
  check("no size is refused", !reads("0.6.1", name, "0", kSha, out));
  check("a negative size is refused", !reads("0.6.1", name, "-5", kSha, out));
  check("a short SHA-256 is refused", !reads("0.6.1", name, "891088", "694e", out));
  check("a SHA-256 with other letters is refused",
        !reads("0.6.1", name, "891088", std::string(63, 'a') + "g", out));
  check("a name with a folder is refused", !reads("0.6.1", "a/b.bin", "891088", kSha, out));
  check("a version with dots only is refused", !reads("..", name, "891088", kSha, out));
  check("a long version is refused", !reads(std::string(21, '1'), name, "891088", kSha, out));
  for (const char* other : {"usp-mini-0.6.1.bin", "usp-mini-0.6.1-nopower.bin", "usp-mini-0.6.1-sdc2-shelly.bin",
                            "usp-mini-0.6.0-shelly.bin", "usp-mini-loader-0.6.1.bin"})
    check("the name of another file is refused", !reads("0.6.1", other, "891088", kSha, out));
  const std::string longest(20, '1');
  check("the longest version fits", reads(longest, "usp-mini-" + longest + "-shelly.bin", "891088", kSha, out));

  JsonDocument empty;
  check("an empty list is refused", !loader::readRelease(empty, kRoom, out));
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
