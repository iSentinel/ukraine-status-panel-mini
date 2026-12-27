// LoaderFactory.h — the home Wi-Fi in the settings of the factory firmware.
//
// The factory firmware of the SmallTV Ultra keeps it in the file /config.json
// (seen with V9.0.40 and V9.0.50): {"a":"name", "p":"password"}. The file
// comes from another firmware, so nothing in it is taken for granted.
#pragma once
#include <ArduinoJson.h>
#include <string.h>

namespace loader {

// A Wi-Fi network: a name of up to 32 bytes, a password of up to 64.
struct Network {
  char name[33];
  char password[65];
};

// Longest settings file that is read. With the longest name and password,
// every character written as \" or \\, the file has 211 bytes.
constexpr size_t kFactoryFileMost = 256;

// Take the network from the `length` bytes of the file. False, with `to`
// unchanged, when the file is damaged, names no network or a field is too long.
inline bool factoryNetwork(const char* text, size_t length, Network& to) {
  JsonDocument file;
  if (deserializeJson(file, text, length)) return false;
  const char* name = file["a"] | "";
  const char* password = file["p"] | "";
  if (!name[0] || strlen(name) >= sizeof(to.name) || strlen(password) >= sizeof(to.password))
    return false;
  strcpy(to.name, name);
  strcpy(to.password, password);
  return true;
}

}  // namespace loader
