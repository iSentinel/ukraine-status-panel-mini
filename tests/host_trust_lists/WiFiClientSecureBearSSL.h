#pragma once
// Host-only stand-in for the certificate store of the ESP8266 TLS library:
// it keeps a copy of every certificate that is added.
#include <cstddef>
#include <cstdint>
#include <vector>

/** After this many certificates the memory "runs out"; -1 is never. */
extern int certificatesThatFit;

namespace BearSSL {
class X509List {
 public:
  bool append(const uint8_t* data, size_t size) {
    if (certificatesThatFit >= 0 && int(added.size()) >= certificatesThatFit) return false;
    added.emplace_back(data, data + size);
    return true;
  }
  size_t getCount() const { return added.size(); }
  std::vector<std::vector<uint8_t>> added;
};
}  // namespace BearSSL
