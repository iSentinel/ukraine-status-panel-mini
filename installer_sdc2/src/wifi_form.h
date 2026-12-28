#pragma once
// Reads the Wi-Fi form of the setup page. A value that does not fit or is
// damaged is refused, never shortened: the clock would look for a network
// that does not exist.
//
// No chip calls in here: tests/test_sdc2_installer_form.cpp runs it on a
// computer.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

constexpr size_t kNameBytes = 32;      // the longest name of a Wi-Fi network
constexpr size_t kPasswordBytes = 64;  // the longest password (64 hex digits)
constexpr size_t kPasswordLeast = 8;   // the shortest one; none = open network

// The longest form: the browser may send every byte as three characters
// (%D0), for example for a name in Ukrainian.
constexpr size_t kFormBytes = sizeof("ssid=&pass=") + 3 * (kNameBytes + kPasswordBytes);

inline int hexValue(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// The value of `name` in a form, decoded into `out` (`size` bytes with the
// end mark). False when it is missing, too long, or has a damaged %XX or a
// zero byte.
inline bool formValue(const char *body, const char *name, char *out, size_t size) {
  const size_t length = strlen(name);
  const char *p = body;
  while (strncmp(p, name, length) != 0 || p[length] != '=') {
    p = strchr(p, '&');
    if (!p) return false;
    ++p;
  }
  size_t n = 0;
  for (p += length + 1; *p && *p != '&'; ++p) {
    char c = *p == '+' ? ' ' : *p;
    if (*p == '%') {
      if (hexValue(p[1]) < 0 || hexValue(p[2]) < 0) return false;
      c = char(hexValue(p[1]) << 4 | hexValue(p[2]));
      p += 2;
    }
    if (!c || n + 1 >= size) return false;
    out[n++] = c;
  }
  out[n] = '\0';
  return true;
}

struct WifiForm {
  char name[kNameBytes + 1];
  char password[kPasswordBytes + 1];
};

// Reads the whole form. Returns nullptr, or what is wrong with it.
inline const char *readWifiForm(const char *body, WifiForm &form) {
  if (!formValue(body, "ssid", form.name, sizeof(form.name)) || !form.name[0])
    return "The Wi-Fi name is missing or longer than 32 bytes. Go back and try again.";
  if (!formValue(body, "pass", form.password, sizeof(form.password)) ||
      (form.password[0] && strlen(form.password) < kPasswordLeast))
    return "The Wi-Fi password must have 8 to 64 characters. Go back and try again.";
  return nullptr;
}
