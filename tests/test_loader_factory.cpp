// The Wi-Fi that the loader reads from the settings of the factory firmware
// (LoaderFactory.h): whole files, damaged files and fields that are too long.
//
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_loader_factory.cpp
#include <cstdio>
#include <string>

#include "loader/LoaderFactory.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The file gives exactly this network.
static bool gives(const std::string& file, const std::string& name, const std::string& password) {
  loader::Network net{};
  return loader::factoryNetwork(file.data(), file.size(), net) && net.name == name &&
         net.password == password;
}

// The file is refused and the network known before stays.
static bool refused(const std::string& file) {
  loader::Network net{"before", "secret"};
  return !loader::factoryNetwork(file.data(), file.size(), net) &&
         std::string(net.name) == "before" && std::string(net.password) == "secret";
}

static std::string fileWith(const std::string& name, const std::string& password) {
  return "{\"a\":\"" + name + "\", \"p\":\"" + password + "\"}";
}

// `count` quote marks as the file writes them.
static std::string quotes(int count) {
  std::string text;
  while (count--) text += "\\\"";
  return text;
}

int main() {
  check("the file of the factory firmware", gives(fileWith("Home", "pass word"), "Home", "pass word"));
  check("quotes and backslashes", gives(fileWith("A\\\"B", "c\\\\d"), "A\"B", "c\\d"));
  check("another alphabet", gives(fileWith("Дім", "пароль"), "Дім", "пароль"));
  check("an open network", gives(fileWith("Home", ""), "Home", ""));
  check("no password field", gives("{\"a\":\"Home\"}", "Home", ""));
  check("other fields do not matter", gives("{\"x\":[1],\"a\":\"Home\",\"p\":\"1\"}", "Home", "1"));

  const std::string name(32, 'n'), password(64, 'p');
  check("the longest name and password", gives(fileWith(name, password), name, password));
  const std::string longest = fileWith(quotes(32), quotes(64));
  check("the longest file fits", longest.size() <= loader::kFactoryFileMost &&
                                     gives(longest, std::string(32, '"'), std::string(64, '"')));
  check("a longer name", refused(fileWith(name + "n", "1")));
  check("a longer password", refused(fileWith("Home", password + "p")));

  loader::Network net{};
  loader::Network shortOne{"B", "2"};
  check("nothing of a longer password stays behind a shorter one",
        loader::setNetwork(net, name.c_str(), password.c_str()) && loader::setNetwork(net, "B", "2") &&
            !memcmp(&net, &shortOne, sizeof(net)));

  check("no name", refused(fileWith("", "1")));
  check("an empty file", refused(""));
  check("a file cut off", refused("{\"a\":\"Home\",\"p\":\"pa"));
  check("not a list of fields", refused("[\"Home\"]") && refused("\"Home\""));
  check("a name that is no text", refused("{\"a\":5,\"p\":\"1\"}"));
  check("erased flash", refused(std::string(64, '\xff')));
  if (failed) std::printf("%d checks failed\n", failed);
  return failed ? 1 : 0;
}
