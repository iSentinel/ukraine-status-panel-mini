// The start of the download of the SDC2 installer
// (installer_sdc2/src/download_start.h): the header of the file is judged
// only when it is complete.
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_download.cpp
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../installer_sdc2/src/download_start.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static uint8_t gBuffer[64];

// Reads a file whose pieces have these lengths; after them comes `end`.
static int readPieces(const std::vector<int>& pieces, int end = 0) {
  size_t next = 0;
  uint8_t byte = 0;
  std::memset(gBuffer, 0xFF, sizeof(gBuffer));
  return readHead(
      [&](uint8_t* out, int size) {
        if (next == pieces.size()) return end;
        const int n = std::min(pieces[next++], size);
        for (int i = 0; i < n; i++) out[i] = byte++;
        return n;
      },
      gBuffer, int(sizeof(gBuffer)));
}

static bool inOrder(int count) {
  for (int i = 0; i < count; i++)
    if (gBuffer[i] != i) return false;
  return true;
}

int main() {
  check("a full buffer at once", readPieces({64}) == 64 && inOrder(64));
  check("a header in three pieces", readPieces({1, 11, 30}) == 42 && inOrder(42));
  check("exactly the header", readPieces({24}) == 24);
  check("a file cut inside the header", readPieces({23}) == 0);
  check("a lost connection", readPieces({10}, -1) == 0 && readPieces({}, -1) == 0);
  check("a byte at a time is given up", readPieces(std::vector<int>(40, 1)) == 0);

  uint8_t head[kHeadBytes] = {0xE9};
  head[12] = 12;
  check("a program for the ESP32-C2", forThisChip(head));
  head[12] = 9;
  check("a program for another chip", !forThisChip(head));
  head[12] = 12;
  head[13] = 1;
  check("another chip with the same low byte", !forThisChip(head));
  check("a text page", !forThisChip(reinterpret_cast<const uint8_t*>("<!doctype html><html><head>")));
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
