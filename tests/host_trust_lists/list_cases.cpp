// Host test of src/TlsRoots.h with the real tables of src/MiniTrustDer.h.
// It prints the certificates that every list loads, one line for each list:
// its name and the certificates as hex text. tests/test_trust_lists.py
// compares them with the PEM texts of src/MiniTrust.h.
#include <cassert>
#include <cstdio>

#include "TlsRoots.h"

int certificatesThatFit = -1;

using namespace uspmini;

namespace {

void printList(const char* name, TrustRef list) {
  TlsRoots roots;
  const size_t count = roots.load(list);
  assert(count > 0 && count == roots.list()->added.size());
  std::printf("%s", name);
  for (const auto& certificate : roots.list()->added) {
    std::printf(" ");
    for (uint8_t value : certificate) std::printf("%02x", value);
  }
  std::printf("\n");
}

// No list and every number after the last one load nothing, so the request
// does not start.
void unknownListsLoadNothing() {
  for (int number = 0; number < 256; ++number) {
    if (number >= 1 && number <= kDerTrustListCount) continue;
    TlsRoots roots;
    assert(roots.load(TrustRef(number)) == 0);
    assert(roots.list()->added.empty());
  }
}

// A list that fits only in part counts as not loaded.
void halfLoadedListIsRefused() {
  for (certificatesThatFit = 0; certificatesThatFit < 4; ++certificatesThatFit) {
    TlsRoots roots;
    assert(roots.load(kWeatherRoots) == 0);
  }
  TlsRoots roots;
  assert(roots.load(kWeatherRoots) == 4);
  certificatesThatFit = -1;
}

}  // namespace

int main() {
  unknownListsLoadNothing();
  halfLoadedListIsRefused();
  // Every list by the name that the requests use.
  printList("kAlertRoots", kAlertRoots);
  printList("kWeatherRoots", kWeatherRoots);
  printList("kAlertGoogleRoots", kAlertGoogleRoots);
  printList("kWeatherX1", kWeatherX1);
  printList("kGoogleRsaRoot", kGoogleRsaRoot);
  printList("kPowerCompactRoots", kPowerCompactRoots);
  printList("kBankRoots", kBankRoots);
  return 0;
}
