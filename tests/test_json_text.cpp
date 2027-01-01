// Tries src/JsonText.h: JSON text is the same as the library writes it, for
// every kind of target, and a target that stops is noticed.
//
// Build and run from the repository folder (ArduinoJson 7.4.3 in $AJ):
//   g++ -std=c++17 -Wall -Wextra -I src -I $AJ tests/test_json_text.cpp -o /tmp/test_json_text
//   /tmp/test_json_text
//
// Every check prints PASS or FAIL; the program ends with 1 when any check
// failed.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "JsonText.h"

namespace {
int failures = 0;

void expect(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}

/** Takes at most `room` bytes, like a full disk. */
struct Target {
  std::string text;
  size_t room;
  size_t write(const uint8_t* data, size_t count) {
    count = std::min(count, room - text.size());
    text.append(reinterpret_cast<const char*>(data), count);
    return count;
  }
};

/** A document with every kind of value. */
void fill(JsonDocument& doc) {
  doc["text"] = "Київ\n\"test\"";
  doc["whole"] = -12;
  doc["large"] = 4294967295u;
  doc["part"] = 50.45f;
  doc["yes"] = true;
  doc["none"] = nullptr;
  doc["list"].add(1);
  doc["list"].add("two");
}

void writing(const JsonDocument& doc, const std::string& right) {
  Target file{"", 4096};
  expect("a target gets the same text as from the library",
         writeJson(doc, file) == right.size() && file.text == right);
  expect("the length is the one of the text", jsonLength(doc) == right.size());
  Target full{"", right.size() - 5};
  expect("a target that takes less: the count says so",
         writeJson(doc, full) == right.size() - 5 && full.text == right.substr(0, right.size() - 5));
}

void intoBuffer(const JsonDocument& doc, const std::string& right) {
  char out[256];
  memset(out, 'x', sizeof(out));
  const size_t size = right.size();
  expect("a buffer with one spare byte gets the text and an end mark",
         writeJson(doc, out, size + 1) == size && right == out && out[size + 1] == 'x');
  memset(out, 'x', sizeof(out));
  expect("a buffer without a spare byte gets no end mark",
         writeJson(doc, out, size) == size && !right.compare(0, size, out, size) && out[size] == 'x');
  memset(out, 'x', sizeof(out));
  expect("nothing is written behind a short buffer", writeJson(doc, out, 7) == 7 && out[7] == 'x');
}

void reading(const std::string& text) {
  JsonDocument doc;
  expect("the text is read back", !readJson(doc, text.data(), text.size()) &&
                                      doc["list"][1] == "two" && doc["whole"] == -12);
  expect("a broken off text is refused",
         readJson(doc, text.data(), text.size() - 1) == DeserializationError::IncompleteInput);
  const std::string deep = "[[[[1]]]]";
  expect("the depth limit holds",
         readJson(doc, deep.data(), deep.size(), 3) == DeserializationError::TooDeep &&
             !readJson(doc, deep.data(), deep.size(), 4) && !readJson(doc, deep.data(), deep.size()));
}
}  // namespace

int main() {
  JsonDocument doc;
  fill(doc);
  std::string right;
  serializeJson(doc, right);
  writing(doc, right);
  intoBuffer(doc, right);
  reading(right);
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures ? 1 : 0;
}
