"""Cross-check all C++ identifiers and streaming parser boundaries."""
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from test_board_profiles import BOARDS, ROOT

sys.path.insert(0, str(ROOT / "tools"))
from image_target import check_target, expected

CPP = r"""
#include <cassert>
#include <cstring>
#include <string>
#include "config.h"
#include "ImageTarget.h"
using namespace targetid;
bool valid(std::string s) {
  Reader r;
  for (uint8_t c : s) r.scan(c);
  const bool result = r.matches();
  r.reset();
  assert(!r.matches());
  return result;
}
int main(int argc, char** argv) {
  assert(argc == 2);
  std::string id = argv[1];
  assert(id == record);
  id.push_back('\0');
  assert(valid(id));
  assert(valid("noise@@@" + id + "other"));
  assert(!valid(id + id));
  for (size_t i = 0; i < id.size(); ++i) {
    auto bad = id;
    bad[i] = '?';
    assert(!valid(bad));
    assert(!valid(id.substr(0,i)));
  }
  for (char c : std::string("SNP")) {
    auto other = id;
    other[id.size()-3] = c;
    assert(valid(other));
  }
  auto wrong = id;
  wrong[4] = '2';
  assert(!valid(wrong + id));
}
"""


def exercise(folder, board, chip, name):
    """Generate every feature flag combination using the real config header."""
    (folder / "sdkconfig.h").write_text(
        f"#define CONFIG_IDF_TARGET_{chip} 1\n" if chip else "")
    arch = "ESP32" if chip else "ESP8266"
    cmd = ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
           "-I", str(folder), "-I", str(ROOT / "src"), f"-DARDUINO_ARCH_{arch}"]
    if board:
        cmd += f"-DUSP_BOARD_{board}".split()   # may bring one more flag
    exe = folder / "parser"
    for suffix, flags in (("", []), ("-noshelly", ["-DUSP_MINI_SHELLY=0"]),
                          ("-nopower", ["-DUSP_MINI_POWER=0", "-DUSP_MINI_SHELLY=0"])):
        subprocess.run(cmd + flags + ["-x", "c++", "-", "-o", str(exe)],
                       input=CPP, text=True, check=True)
        subprocess.run([exe, expected(name + suffix)], check=True)
        check_region(name + suffix)


def check_region(variant):
    """Verify the host tool checks only the in-image region."""
    header = bytearray(4096 if variant.startswith("esp8266") else 288)
    record = expected(variant).encode("ascii") + b"\0"
    if len(header) == 288:
        struct.pack_into("<I", header, 28, 400)
    assert check_target(header + record, variant) == expected(variant)
    for bad in (record[:-1], record * 2, b"@USP9" + record,
                record.replace(b":app:", b":ldr:")):
        try:
            check_target(header + bad, variant)
        except ValueError:
            continue
        raise AssertionError("invalid target accepted")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        for target, macro, platform, _ in BOARDS:
            exercise(Path(temp), macro, platform, target)
    print(f"PASS: {3 * len(BOARDS)} target records")
