#include "../src/MiniFactoryReset.h"
#include <cassert>
#include <cstdlib>
#include <string>

struct ResetSettings {
  static bool failAllocation;
  static bool failDefaults;
  static unsigned outstanding;
  bool integrityFailed = false;
  bool apBlocked = false;
  std::string apPass = "old-password";

  static void* operator new(size_t n, const std::nothrow_t&) noexcept {
    if (failAllocation) return nullptr;
    void* p = std::malloc(n);
    if (p) ++outstanding;
    return p;
  }
  static void operator delete(void* p) noexcept {
    if (p) --outstanding;
    std::free(p);
  }
  void setDefaults() {
    apPass = "new-password";
    integrityFailed = failDefaults;
  }
};
bool ResetSettings::failAllocation = false;
bool ResetSettings::failDefaults = false;
unsigned ResetSettings::outstanding = 0;

int main() {
  ResetSettings live;
  unsigned calls = 0;
  auto save = [&](const ResetSettings& candidate) {
    ++calls;
    assert(candidate.apPass == "new-password");
    assert(live.apPass == "old-password");
    return true;
  };
  ResetSettings::failAllocation = true;
  assert(!uspmini::factoryResetAtomically(live, save));
  assert(ResetSettings::outstanding == 0);
  assert(calls == 0 && live.apPass == "old-password");
  ResetSettings::failAllocation = false;
  ResetSettings::failDefaults = true;
  assert(!uspmini::factoryResetAtomically(live, save));
  assert(ResetSettings::outstanding == 0);
  assert(calls == 0 && live.apPass == "old-password");
  ResetSettings::failDefaults = false;
  assert(!uspmini::factoryResetAtomically(live, [&](const ResetSettings&) {
    ++calls;
    return false;
  }));
  assert(ResetSettings::outstanding == 0);
  assert(calls == 1 && live.apPass == "old-password");
  assert(uspmini::factoryResetAtomically(live, save));
  assert(ResetSettings::outstanding == 0);
  assert(calls == 2 && live.apPass == "new-password");
}
