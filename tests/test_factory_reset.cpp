// Exercise the reset transaction without a device or a filesystem.
#include "MiniFactoryReset.h"
#include <cassert>
#include <string>

namespace {
struct Config {
  static bool deny, invalid;
  static int allocations, defaults;
  bool integrityFailed=false, apBlocked=false;
  std::string apPass="previous-password";

  static void* operator new(size_t size, const std::nothrow_t&) noexcept {
    if(deny)return nullptr;
    void* p=::operator new(size,std::nothrow);
    if(p)++allocations;
    return p;
  }
  static void operator delete(void* p) noexcept {
    --allocations;
    ::operator delete(p);
  }
  void setDefaults() {
    ++defaults;
    apPass=invalid?"short":"factory-password";
  }
};
bool Config::deny=false, Config::invalid=false;
int Config::allocations=0, Config::defaults=0;

void check(bool deny, bool invalid, bool writable) {
  Config live;
  Config::deny=deny;
  Config::invalid=invalid;
  Config::defaults=0;
  int saves=0;
  const bool ok=uspmini::factoryResetAtomically(live,[&](const Config& next) {
    ++saves;
    assert(live.apPass=="previous-password");
    assert(next.apPass=="factory-password");
    return writable;
  });
  assert(Config::defaults==(deny?0:1));
  assert(saves==(!deny&&!invalid?1:0));
  assert(ok==(!deny&&!invalid&&writable));
  assert(live.apPass==(ok?"factory-password":"previous-password"));
  assert(Config::allocations==0);
}
}  // namespace

int main() {
#if !defined(ARDUINO_ARCH_ESP32)
  check(true,false,true);   // no memory for a candidate
#endif
  check(false,true,true);   // unusable defaults
  check(false,false,false); // failed persistence
  check(false,false,true);  // commit after persistence
}
