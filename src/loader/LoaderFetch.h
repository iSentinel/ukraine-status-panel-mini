// LoaderFetch.h — ask GitHub for the list or for the file, and say what went
// wrong when the answer is of no use.
//
// The reason code decides whether the loader tries again (LoaderRetry.h). A
// lost connection gives "list" or "download". An answer that came whole but
// is wrong gives another code: asking again would not help.
//
// Pure: the HTTP client and the clock are given by the caller, so
// tests/test_loader_fetch.cpp runs it on a computer.
#pragma once
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <memory>
#include <new>
#include "LoaderBody.h"
#include "LoaderRelease.h"

namespace loader {

constexpr uint32_t kSilenceMs = 15000;     // longest wait for the next bytes
constexpr BodyLimits kListLimits = {kSilenceMs, 30000};
constexpr BodyLimits kFileLimits = {kSilenceMs, 300000};

// Ask for `url`. True when the answer is 200: its size is known then.
template <typename Http, typename Tls>
bool openUrl(Http& http, Tls& tls, const char* url) {
  http.setTimeout(kSilenceMs);
  http.useHTTP10(true);   // the plain body, not cut into chunks
  return http.begin(tls, url) && http.GET() == 200;
}

// Read the list of the latest release into `out`. `room` is the largest
// file that fits. Returns the reason code, or nullptr when all is well.
template <typename Http, typename Tls, typename Now, typename Idle>
const char* fetchList(Http& http, Tls& tls, uint32_t room, Release& out, Now now, Idle idle) {
  if (!openUrl(http, tls, kListUrl)) return "list";
  const int size = http.getSize();
  if (size <= 0 || size > kListMax) return "bad-list";
  std::unique_ptr<char[]> text(new (std::nothrow) char[kListMax]);
  if (!text) return "memory";
  size_t length = 0;
  const auto keep = [&](uint8_t* data, size_t n) {
    memcpy(text.get() + length, data, n);
    length += n;
    return true;
  };
  if (!readBody(http.getStream(), uint32_t(size), kListLimits, keep, now, idle)) return "list";
  http.end();
  JsonDocument list;
  const DeserializationError error = deserializeJson(list, text.get(), length);
  if (error == DeserializationError::NoMemory) return "memory";
  return !error && readRelease(list, room, out) ? nullptr : "bad-list";
}

// Read the file of `release` and pass it on in pieces: take(data, length)
// returns false to stop. Returns the reason code, or nullptr.
template <typename Http, typename Tls, typename Take, typename Now, typename Idle>
const char* fetchFile(Http& http, Tls& tls, const Release& release, Take take, Now now, Idle idle) {
  if (!openUrl(http, tls, release.url)) return "download";
  const int size = http.getSize();
  if (size <= 0 || uint32_t(size) != release.size) return "size";
  return readBody(http.getStream(), release.size, kFileLimits, take, now, idle) ? nullptr : "download";
}

}  // namespace loader
