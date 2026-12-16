// Host test for MiniSetupReason.h: the join failure line under the setup QR.
#include <cassert>
#include <cstdio>
#include <cstring>

#include "MiniSetupReason.h"

using uspmini::setupReasonLine;

// A short text is shown as it is, network name included.
static void shortTextStaysWhole() {
  const char* why = "Home: wrong password? (15)";
  assert(setupReasonLine(why) == why);
}

// A long network name is dropped; the reason and its code stay.
static void longNameIsDropped() {
  const char* why = "A-very-long-network-name-of-32-ch: network not found (201)";
  assert(strcmp(setupReasonLine(why), "network not found (201)") == 0);
}

// A network name with ": " in it: only the text after the last one is kept.
static void colonInNameUsesLastOne() {
  const char* why = "Cafe: free Wi-Fi for all guests here: no IP (DHCP)";
  assert(strcmp(setupReasonLine(why), "no IP (DHCP)") == 0);
}

// No ": " at all: the text is returned unchanged, never cut to nothing.
static void noSeparatorKeepsText() {
  const char* why = "Invalid AP password; repair required, please";
  assert(setupReasonLine(why, 10) == why);
}

// No failure yet: an empty line, never a null pointer.
static void missingTextIsEmpty() {
  assert(strcmp(setupReasonLine(nullptr), "") == 0);
  assert(strcmp(setupReasonLine(""), "") == 0);
}

// Exactly the limit still fits.
static void limitIsInclusive() {
  const char* why = "abcdefghij: x";   // 13 characters
  assert(setupReasonLine(why, 13) == why);
  assert(strcmp(setupReasonLine(why, 12), "x") == 0);
}

int main() {
  shortTextStaysWhole();
  longNameIsDropped();
  colonInNameUsesLastOne();
  noSeparatorKeepsText();
  missingTextIsEmpty();
  limitIsInclusive();
  std::puts("test_setup_reason: all passed");
  return 0;
}
