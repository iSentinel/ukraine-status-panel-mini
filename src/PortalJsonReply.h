#pragma once
#include "JsonText.h"
#include <memory>
#include <new>

namespace smalltv {
// Consumes the document. Keep only a complete, independently owned reply
// while the network stack allocates headers and waits for the browser.
inline std::unique_ptr<char[]> takeJsonReply(JsonDocument& doc, size_t& size) {
  std::unique_ptr<char[]> out;
  size = 0;
  if (!doc.overflowed()) {
    doc.shrinkToFit();
    const size_t expected = jsonLength(doc);
    if (expected && expected < SIZE_MAX) {
      // One spare byte also detects output longer than the measured length.
      out.reset(new (std::nothrow) char[expected + 1]);
      if (out && writeJson(doc, out.get(), expected + 1) == expected)
        size = expected;
      else
        out.reset();
    }
  }
  doc.clear();
  return out;
}
}  // namespace smalltv
