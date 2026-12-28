// The SDC2 installer changes the clock's flash layout once. This test
// checks that the new layout, made from the factory one, is exactly the
// layout the USP Mini firmware for this clock is built for.
//
// Both layouts are read from their lists in the repository, so the test
// follows them when they change:
//   installer_sdc2/partitions-factory.csv   the factory layout
//   partitions/usp_sdc2_4mb_ota.csv         the USP Mini layout
//
// Build: g++ -std=c++17 -I src tests/test_sdc2_installer_table.cpp
// Run it from the repository folder.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../installer_sdc2/src/relay_table.h"
#include "../installer_sdc2/src/start_check.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// One line of a partition list.
struct Part {
  std::string name;
  uint8_t type = 0, subtype = 0;
  uint32_t offset = 0, size = 0;
};

static const size_t kEntry = 32;          // bytes of one entry in the table
static const uint8_t kFakeDigest = 0xA5;  // what the stand-in checksum writes

static std::string trimmed(const std::string& text) {
  const size_t first = text.find_first_not_of(" \t\r");
  if (first == std::string::npos) return "";
  return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

// The number the flash table stores for a partition kind, by its name in
// the list. Only the kinds these two lists use.
static uint8_t subtypeOf(const std::string& name) {
  if (name == "nvs") return 0x02;
  if (name == "ota") return 0x00;
  if (name == "ota_0") return 0x10;
  if (name == "ota_1") return 0x11;
  if (name == "spiffs") return 0x82;
  std::printf("FAILED: unknown partition kind %s\n", name.c_str());
  std::exit(1);
}

// Reads a partition list (name, type, kind, offset, size on each line).
static std::vector<Part> readList(const char* path) {
  std::vector<Part> parts;
  std::ifstream file(path);
  for (std::string line; std::getline(file, line);) {
    line = trimmed(line);
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> cells;
    std::stringstream row(line);
    for (std::string cell; std::getline(row, cell, ',');) cells.push_back(trimmed(cell));
    if (cells.size() < 5) continue;
    Part part;
    part.name = cells[0];
    part.type = cells[1] == "app" ? 0 : 1;
    part.subtype = subtypeOf(cells[2]);
    part.offset = uint32_t(std::strtoul(cells[3].c_str(), nullptr, 0));
    part.size = uint32_t(std::strtoul(cells[4].c_str(), nullptr, 0));
    parts.push_back(part);
  }
  return parts;
}

// Writes the list the way the chip keeps it in flash: 32 bytes for each
// partition, then (when asked) the line that holds the checksum.
static void toFlashTable(const std::vector<Part>& parts, bool withChecksum, uint8_t* table) {
  std::memset(table, 0xFF, RELAY_TABLE_BYTES);
  size_t at = 0;
  for (const Part& part : parts) {
    uint8_t* entry = table + at;
    std::memset(entry, 0, kEntry);
    entry[0] = 0xAA;
    entry[1] = 0x50;
    entry[2] = part.type;
    entry[3] = part.subtype;
    std::memcpy(entry + 4, &part.offset, 4);
    std::memcpy(entry + 8, &part.size, 4);
    std::memcpy(entry + 12, part.name.c_str(), part.name.size() < 16 ? part.name.size() : 16);
    at += kEntry;
  }
  if (!withChecksum) return;
  table[at] = table[at + 1] = 0xEB;
  std::memset(table + at + 16, kFakeDigest, 16);
}

// Stand-in for the chip's MD5: remembers what it was asked to cover.
static const uint8_t* gCovered = nullptr;
static size_t gCoveredBytes = 0;
static void fakeMd5(const uint8_t* data, size_t length, uint8_t digest[16]) {
  gCovered = data;
  gCoveredBytes = length;
  std::memset(digest, kFakeDigest, 16);
}

// The factory layout turns into exactly the USP Mini layout.
static void checkNewLayout(const std::vector<Part>& factory, const std::vector<Part>& wanted) {
  static uint8_t old[RELAY_TABLE_BYTES], made[RELAY_TABLE_BYTES], expected[RELAY_TABLE_BYTES];
  for (const bool withChecksum : {true, false}) {
    toFlashTable(factory, withChecksum, old);
    toFlashTable(wanted, withChecksum, expected);
    gCovered = nullptr;
    gCoveredBytes = 0;
    const char* why = relay_build_table_md5(old, made, fakeMd5);
    check(withChecksum ? "factory layout with a checksum line is accepted"
                       : "factory layout without a checksum line is accepted",
          why == nullptr);
    check("the new layout is the USP Mini layout, byte for byte",
          std::memcmp(made, expected, RELAY_TABLE_BYTES) == 0);
    check("the start check knows both layouts (start_check.h)",
          layoutOf(old, sizeof(old)) == Layout::Factory && layoutOf(made, sizeof(made)) == Layout::Installed);
    if (withChecksum)
      check("the checksum covers exactly the partition lines",
            gCovered == made && gCoveredBytes == wanted.size() * kEntry);
    else
      check("no checksum line is added when there was none", gCovered == nullptr);
  }
}

// Anything that is not the factory layout is refused, so the installer
// never rewrites a table it does not know.
static void checkRefusals(const std::vector<Part>& factory) {
  static uint8_t old[RELAY_TABLE_BYTES], made[RELAY_TABLE_BYTES];
  std::vector<Part> odd = factory;
  odd[2].subtype = 0x12;  // the first program slot renamed: one slot short
  toFlashTable(odd, true, old);
  check("a layout with one program slot is refused", relay_build_table_md5(old, made, fakeMd5) != nullptr);

  odd = factory;
  Part extra;
  extra.name = "extra";
  extra.type = 1;
  extra.subtype = 0x02;
  extra.offset = 0x3F0000;
  extra.size = 0x10000;
  odd.push_back(extra);
  toFlashTable(odd, true, old);
  check("a layout with an unknown partition among the programs is refused",
        relay_build_table_md5(old, made, fakeMd5) != nullptr);

  std::memset(old, 0xFF, sizeof(old));
  check("an empty table is refused", relay_build_table_md5(old, made, fakeMd5) != nullptr);
}

int main() {
  const std::vector<Part> factory = readList("installer_sdc2/partitions-factory.csv");
  const std::vector<Part> wanted = readList("partitions/usp_sdc2_4mb_ota.csv");
  check("both partition lists were read", factory.size() == 5 && wanted.size() == 5);
  if (failed) return 1;
  checkNewLayout(factory, wanted);
  checkRefusals(factory);
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
