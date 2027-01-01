// Host test for src/TlsPause.cpp (issue 431): the long calculations of the
// TLS library let the Wi-Fi library work. The library and the core are
// played by small stand-ins; how long a real calculation runs without a
// pause has to be measured on a panel.
#define ARDUINO_ARCH_ESP8266
#include "../src/TlsPause.cpp"

#include <cassert>
#include <cstdio>
#include <cstring>

const br_ec_impl br_ec_all_m15 = {
    (1u << BR_EC_secp256r1) | (1u << BR_EC_curve25519), 42};

namespace {
int g_turns = 0;            // turns offered to the Wi-Fi library
uint32_t g_interval = 0;
}  // namespace

extern "C" void optimistic_yield(uint32_t intervalUs) {
  ++g_turns;
  g_interval = intervalUs;
}

extern "C" void __real_br_ccopy(uint32_t copy, void* to, const void* from, size_t size) {
  if (copy) memcpy(to, from, size);
}

static void testEveryCopyOffersATurn() {
  const char from[] = "new";
  char to[] = "old";
  __wrap_br_ccopy(0, to, from, sizeof to);
  assert(!strcmp(to, "old"));   // the original decides what is copied
  __wrap_br_ccopy(1, to, from, sizeof to);
  assert(!strcmp(to, "new"));
  assert(g_turns == 2 && g_interval == tlspause::kEveryUs);
}

static void testOnlyCurvesThatPause() {
  br_ssl_engine_context engine = {&br_ec_all_m15};
  tlspause::chooseCurves(engine);
  assert(engine.iec != &br_ec_all_m15);
  assert(engine.iec->supported_curves == 1u << BR_EC_secp256r1);
  assert(engine.iec->functions == br_ec_all_m15.functions);   // the rest is kept
}

int main() {
  testEveryCopyOffersATurn();
  testOnlyCurvesThatPause();
  puts("tls pause: ok");
}
