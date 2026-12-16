// MiniSetupReason.h — fit the last Wi-Fi join failure into one screen line.
//
// The failure text from Net.cpp looks like "MyNetwork: wrong password? (15)".
// With a long network name it is wider than the line under the setup QR
// code. Then only the part after the network name is shown: the reason and
// its code matter more for finding the cause than the name, which the
// person already knows.
#pragma once
#include <stddef.h>
#include <string.h>

namespace uspmini {

// Characters of the small (6 pixel wide) font that fit in 232 pixels, the
// width the screen code leaves for a line.
constexpr size_t kSetupLineChars = 38;

// `why` itself when it fits in `maxChars`; otherwise the text after its
// last ": ". When there is no ": ", `why` is returned unchanged (the screen
// then cuts it at the edge). Never returns nullptr: a missing text is "".
inline const char* setupReasonLine(const char* why,
                                   size_t maxChars = kSetupLineChars) {
  if (!why) return "";
  if (strlen(why) <= maxChars) return why;
  const char* tail = nullptr;
  // Find the last ": " (a network name may itself contain one).
  for (const char* p = strstr(why, ": "); p; p = strstr(p + 1, ": "))
    tail = p + 2;
  return tail ? tail : why;
}

}  // namespace uspmini
