// Tries src/ImageCheck.h on a computer, with real firmware files.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_image_check.cpp -o /tmp/test_image_check
//   /tmp/test_image_check firmware/0.4.2/usp-mini-0.4.2.bin
//
// For each file given, the good file must pass, and damaged copies must be
// refused with the right reason: one changed byte, a cut-off end, an extra
// byte, a gzip start, an ESP32-like start address and a file too big for
// the flash. The program prints PASS or FAIL per case and exits with 1 on
// any FAIL.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include "ImageCheck.h"

using imagecheck::Checker;
using imagecheck::Fault;

static int g_failed = 0;

// Feed the bytes in pieces of 1000, like an upload does, then finish.
static Fault run(const std::vector<uint8_t>& file, uint32_t room) {
  Checker check;
  check.begin(room);
  for (size_t at = 0; at < file.size(); at += 1000) {
    size_t n = file.size() - at < 1000 ? file.size() - at : 1000;
    if (check.feed(file.data() + at, n) != Fault::None) break;
  }
  return check.finish();
}

static void expect(const char* name, Fault got, Fault want) {
  bool ok = got == want;
  if (!ok) g_failed++;
  std::printf("  %s %-14s got %s\n", ok ? "PASS" : "FAIL", name,
              imagecheck::faultCode(got));
}

static void checkFile(const char* path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> good((std::istreambuf_iterator<char>(in)), {});
  std::printf("%s (%zu bytes)\n", path, good.size());
  // A file that is missing or empty is a failed check, not a skipped one.
  if (!in.good() && !in.eof()) good.clear();
  if (good.size() < 200) {
    std::printf("  FAIL cannot read the file, or it is too small\n");
    g_failed++;
    return;
  }
  const uint32_t room = 1 << 20;
  expect("good", run(good, room), Fault::None);
  auto bad = good;
  bad[bad.size() / 2] ^= 1;
  expect("one byte", run(bad, room), Fault::Crc);
  bad = good;
  bad.resize(bad.size() - 100);
  expect("cut off", run(bad, room), Fault::Truncated);
  bad = good;
  bad.push_back(0);
  expect("extra byte", run(bad, room), Fault::Size);
  bad = good;
  bad[0] = 0x1F;
  expect("gzip", run(bad, room), Fault::Gzip);
  bad = good;
  bad[6] = 0x38;   // start address 0x4038xxxx instead of 0x4010xxxx
  expect("esp32 start", run(bad, room), Fault::NotEsp8266);
  expect("too big", run(good, (uint32_t)good.size() - 1), Fault::Size);
}

int main(int argc, char** argv) {
  // Without a file nothing would be checked: that must not look like a pass.
  if (argc < 2) {
    std::printf("usage: %s <firmware.bin>...\n", argv[0]);
    return 2;
  }
  for (int i = 1; i < argc; i++) checkFile(argv[i]);
  std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
  return g_failed ? 1 : 0;
}
