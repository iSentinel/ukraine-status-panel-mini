#pragma once
// Writing and reading JSON text, for the whole firmware.
//
// The JSON library makes its own copy of the writing code for every kind of
// target (a file, a web reply, a buffer) and of the reading code for every
// kind of source. All of them go through this file, so that the firmware has
// one copy of each. Only a source that is read piece by piece, without a
// buffer for the whole text (the settings file), needs its own reading code.
// tests/test_one_json_copy.py checks that nothing else calls the library.
#include <ArduinoJson.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

/** Hands JSON text on to any object that has write(const uint8_t*, size_t). */
class JsonTarget {
 public:
  template <class Target>
  explicit JsonTarget(Target& to) : to_(&to), write_(&writeTo<Target>) {}
  size_t write(uint8_t c) { return write(&c, 1); }
  size_t write(const uint8_t* text, size_t count) { return write_(to_, text, count); }

 private:
  template <class Target>
  static size_t writeTo(void* to, const uint8_t* text, size_t count) {
    return static_cast<Target*>(to)->write(text, count);
  }
  void* to_;
  size_t (*write_)(void*, const uint8_t*, size_t);
};

/** Write `json` to `to`. Returns the number of bytes it took. */
template <class Target>
size_t writeJson(JsonVariantConst json, Target& to) {
  JsonTarget target(to);
  return serializeJson(json, target);
}

/** Length of the text of `json`, without an end mark. */
inline size_t jsonLength(JsonVariantConst json) {
  struct Counter {
    size_t write(const uint8_t*, size_t count) { return count; }
  } counter;
  return writeJson(json, counter);
}

/**
 * Write `json` into the `size` bytes of `out`, and an end mark when one more
 * byte is free. Returns the number of bytes without the end mark; the rest of
 * a longer text is left out.
 */
inline size_t writeJson(JsonVariantConst json, char* out, size_t size) {
  struct Buffer {
    char* at;
    size_t room;
    size_t write(const uint8_t* text, size_t count) {
      if (count > room) count = room;
      memcpy(at, text, count);
      at += count;
      room -= count;
      return count;
    }
  } buffer{out, size};
  const size_t written = writeJson(json, buffer);
  if (buffer.room) *buffer.at = 0;
  return written;
}

/**
 * Read `length` bytes of JSON text into `doc`.
 *
 * @param depth how many objects and lists may be inside each other.
 */
__attribute__((noinline)) inline DeserializationError readJson(
    JsonDocument& doc, const char* text, size_t length,
    uint8_t depth = ARDUINOJSON_DEFAULT_NESTING_LIMIT) {
  return deserializeJson(doc, text, length, DeserializationOption::NestingLimit(depth));
}
