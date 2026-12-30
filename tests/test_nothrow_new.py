#!/usr/bin/env python3
"""Check new (std::nothrow) of a build without C++ exceptions.

Such a build cannot catch the exception of the ordinary new, so there a
failed new (std::nothrow) would restart the panel instead of giving
nullptr. src/NothrowNew.cpp puts that right. The test program copies the
panel: its ordinary new stops the program when there is no memory.

1. With src/NothrowNew.cpp a request that is too large gives nullptr, and
   ordinary requests work, also one for 0 bytes.
2. Without it the same program is stopped: the test really sees the fault.
3. The SDC2, C2 and NM-TV-154 builds turn exceptions off, and no source
   file of the panel uses try, catch or throw.

Run: python3 tests/test_nothrow_new.py (no device, no network).
Needs: g++ with C++17, loguru (pip install loguru).
"""
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import page_builds  # noqa: E402

SMALL_BUILDS = ("usp_mini_nmtv_noshelly", "usp_mini_nmtv_nopower",
                "usp_mini_nmtv_nopower_touch",
                *(f"usp_mini_{board}{kind}" for board in ("sdc2", "c2")
                  for kind in ("", "_noshelly", "_nopower")))
PROGRAM = r"""
#include <cstdint>
#include <cstdlib>
#include <new>
// The ordinary new of a panel without exceptions: no memory, no return.
void* operator new(std::size_t size) {
  void* p = std::malloc(size);
  if (!p) std::abort();
  return p;
}
void* operator new[](std::size_t size) { return operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
int main() {
  volatile std::size_t huge = PTRDIFF_MAX;
  if (operator new(huge, std::nothrow)) return 1;
  if (operator new[](huge, std::nothrow)) return 2;
  char* small = new (std::nothrow) char[16];
  if (!small) return 3;
  small[15] = 1;
  delete[] small;
  void* empty = operator new(0, std::nothrow);
  if (!empty) return 5;
  operator delete(empty);
  int* one = new (std::nothrow) int(7);
  if (!one || *one != 7) return 4;
  delete one;
  return 0;
}
"""


def run_program(*sources):
    """Build PROGRAM with `sources`, without exceptions; its exit code."""
    with tempfile.TemporaryDirectory() as folder:
        main = Path(folder) / "main.cpp"
        main.write_text(PROGRAM, encoding="utf-8")
        program = Path(folder) / "program"
        subprocess.run(
            ["g++", "-std=c++17", "-Wall", "-Wextra", "-fno-exceptions",
             "-DARDUINO_ARCH_ESP32", str(main), *map(str, sources),
             "-o", str(program)], check=True)
        return subprocess.run([str(program)], check=False,
                              stderr=subprocess.DEVNULL).returncode


def code_only(text):
    """C++ text without comments and strings."""
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', " ", text,
                  flags=re.DOTALL)


class NothrowNewTests(unittest.TestCase):
    """src/NothrowNew.cpp and the builds that need it."""

    def test_no_memory_gives_nullptr(self):
        self.assertEqual(run_program(ROOT / "src" / "NothrowNew.cpp"), 0)

    def test_fault_is_seen_without_the_file(self):
        self.assertNotEqual(run_program(), 0)

    def test_small_builds_have_no_exceptions(self):
        ini = page_builds.read_ini()
        for build in SMALL_BUILDS:
            with self.subTest(build=build):
                flags = page_builds.build_flags(ini, build).split()
                self.assertIn("-fno-exceptions", flags)
                options = page_builds.section_value(
                    ini, f"env:{build}", "custom_sdkconfig").split()
                self.assertIn("CONFIG_COMPILER_CXX_EXCEPTIONS=n", options)

    def test_sources_use_no_exceptions(self):
        for path in sorted((ROOT / "src").rglob("*")):
            if path.suffix in (".h", ".cpp") and path.name != "webui.h":
                with self.subTest(file=path.name):
                    code = code_only(path.read_text(encoding="utf-8"))
                    self.assertNotRegex(code, r"\b(try|catch|throw)\b")


if __name__ == "__main__":
    unittest.main()
