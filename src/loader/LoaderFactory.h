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

// Put name and password into `to`. False, with `to` unchanged, when there is
// no name or one of them is too long. The rest of both fields becomes zeros:
// the fields are later saved whole, and nothing of a longer password that was
// there before may go with them.
inline bool setNetwork(Network& to, const char* name, const char* password) {
  if (!name[0] || strlen(name) >= sizeof(to.name) || strlen(password) >= sizeof(to.password))
    return false;
  Network next = {};
  strcpy(next.name, name);
  strcpy(next.password, password);
  to = next;
  return true;
}

// Longest settings file that is read. With the longest name and password,
// every character written as \" or \\, the file has 211 bytes.
constexpr size_t kFactoryFileMost = 256;

// Take the network from the `length` bytes of the file. False, with `to`
// unchanged, when the file is damaged, names no network or a field is too long.
inline bool factoryNetwork(const char* text, size_t length, Network& to) {
  JsonDocument file;
  if (deserializeJson(file, text, length)) return false;
  return setNetwork(to, file["a"] | "", file["p"] | "");
}

}  // namespace loader
