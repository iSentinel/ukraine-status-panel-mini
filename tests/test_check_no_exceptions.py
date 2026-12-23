#!/usr/bin/env python3
"""Checks of the exception check (tools/check_no_exceptions.py).

No compiler is run: the output of objdump is written here, in the shape
the ESP32-C2 tools print (copied from CI run 51429896111). The check on
the real build runs in CI (.github/workflows/ci.yml).
Run: python3 tests/test_check_no_exceptions.py (needs loguru).
"""
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import check_no_exceptions as cne  # noqa: E402

GOOD = """
420337e2 <_ZnwjRKSt9nothrow_t>:
420337e2:\te111                \tbnez\ta0,420337e6 <_ZnwjRKSt9nothrow_t+0x4>
420337e4:\t4505                \tli\ta0,1
420337e6:\tfe356317          \tauipc\tt1,0xfe356
420337ea:\te9030067          \tjr\t-368(t1) # 40389676 <malloc>

420337ee <_ZnajRKSt9nothrow_t>:
420337ee:\te111                \tbnez\ta0,420337f2 <_ZnajRKSt9nothrow_t+0x4>
420337f6:\te8430067          \tjr\t-380(t1) # 40389676 <malloc>

420ec3a0 <_ZdlPv>:
420ec3a4:\t2d830067          \tjr\t728(t1) # 40389680 <free>
"""
# The C++ library's own version: it goes through the ordinary new.
LIBRARY = GOOD.replace(
    "-368(t1) # 40389676 <malloc>", "-368(t1) # 420ec3ae <_Znwj>")


class ProgramTests(unittest.TestCase):
    """The sections and the functions of a program are judged."""

    def problems(self, disassembly):
        """Problems of the memory functions in `disassembly`."""
        return cne.memory_problems(cne.jump_targets(disassembly))

    def test_good_program_passes(self):
        self.assertEqual(self.problems(GOOD), [])

    def test_version_of_the_library_fails(self):
        problems = self.problems(LIBRARY)
        self.assertEqual(len(problems), 1)
        self.assertIn("_Znwj", problems[0])

    def test_missing_function_fails(self):
        self.assertEqual(len(self.problems("")), len(cne.MEMORY_FUNCTIONS))

    def test_other_delete_fails(self):
        self.assertEqual(len(self.problems(
            GOOD.replace("<free>", "<heap_caps_free_other>"))), 1)

    def test_aligned_nothrow_fails(self):
        name = "_ZnwjSt11align_val_tRKSt9nothrow_t"
        problems = self.problems(GOOD + f"\n420ec400 <{name}>:\n")
        self.assertEqual(problems, [
            f"{name} is not covered by src/NothrowNew.cpp"])

    def test_exception_tables_fail(self):
        self.assertEqual(cne.table_problems({".flash.text": 5}), [])
        self.assertEqual(len(cne.table_problems({".eh_frame": 92976})), 1)


if __name__ == "__main__":
    unittest.main()
