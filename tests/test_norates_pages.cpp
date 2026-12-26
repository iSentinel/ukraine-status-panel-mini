// A build without the currency screen and the crypto screen
// (-D USP_MINI_CURRENCY=0 -D USP_MINI_CRYPTO=0): the local API does not
// know their names and the running panel leaves them out, but the saved
// bits are kept, so the owner's choice comes back after an update to a
// build that has the screens. The monobank memory area is not used either:
// monobank is a source of the currency screen only.
#define USP_MINI_CURRENCY 0
#define USP_MINI_CRYPTO 0
#define USP_MINI_MONO_IRAM 1   // as the ESP8266 builds set it
#include <cassert>
#include <cstdio>
#include "MiniCryptoRates.h"
#include "MiniRotation.h"

static_assert(!USP_MINI_MONO_IRAM && !uspmini::monoiram::enabled,
              "no monobank code without the currency screen");

int main() {
  using namespace uspmini;
  constexpr uint16_t kRates = kCurrencyPageMask | kCryptoPageMask;
  Page page = Page::Time;
  // The names are unknown, so /api/screen?page=currency is refused.
  assert(!pageByName("currency", page));
  assert(!pageByName("crypto", page));
  assert(page == Page::Time);
  // Other names still work, also those next to them in the list.
  assert(pageByName("voltage", page) && page == Page::Voltage);
  assert(pageByName("fuel", page) && page == Page::Fuel);
  // The bits stay as they are in the saved settings.
  assert(savedScreens(kRates | kTimePageMask) == (kRates | kTimePageMask));
  // The running panel leaves the screens out; with nothing else it shows
  // the clock.
  assert(visibleScreens(kRates | kWeatherPageMask) == kWeatherPageMask);
  assert(visibleScreens(kRates) == kTimePageMask);
  // The settings are still checked by the same rules (a backup from
  // another build loads), and the fuel, sports and air downloads still
  // have their waits.
  assert(validCurrencySource(1) && validCurrencyList(7) && validCoinMask(kAllCoins));
  assert(currencyDelay(false, 429) == 3600000UL && currencyDelay(false, 500) == 600000UL);
  std::puts("PASS: no rates build: names unknown, screens hidden, saved bits kept");
}
