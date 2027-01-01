#!/usr/bin/env python3
"""Check that reports are sent only by the diagnostic firmware.

docs/DIAG_FIRMWARE.md promises that every other firmware sends nothing.
So this test checks that:

1. only the build usp_mini_ultra_diag sets USP_MINI_DIAG_REPORTS=1;
2. without that flag src/MiniDiag.cpp has no code at all, and every line of
   the other files that uses the reports is inside "#if USP_MINI_DIAG_REPORTS";
3. the diagnostic firmware is not a release: no update list and no tool
   that makes a release names it.

The CI also looks for the address of the server in every finished program.

Run: python3 tests/test_diag_firmware.py
"""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from page_builds import effective_defines, read_ini  # noqa: E402

FLAG = "USP_MINI_DIAG_REPORTS"
BUILD = "usp_mini_ultra_diag"
# The files that are the diagnostic firmware itself.
OWN = {"MiniDiag.h", "MiniDiag.cpp", "MiniDiagReport.h", "diag_page.h", "diag.html"}
USES = re.compile(r"miniDiag\b|MiniDiag::|usp-reports|DIAG_HTML|serviceDiag|sendDiag")


def without_flag(text):
    """The lines of a C++ file that a build without the flag compiles.

    Only the conditions with the flag are followed; all others count as
    true, so a line is never missed.
    """
    kept, open_parts = [], []   # for each open #if: is it left out, None for others
    for line in text.splitlines():
        word = line.strip()
        if word.startswith("#if"):
            mine = {f"#if {FLAG}": True, f"#if !{FLAG}": False}
            open_parts.append(mine.get(word.split("  ")[0].strip()))
        elif word.startswith("#else") and open_parts[-1] is not None:
            open_parts[-1] = not open_parts[-1]
        elif word.startswith("#endif"):
            open_parts.pop()
        elif True not in open_parts:
            kept.append(line)
    return kept


class DiagFirmware(unittest.TestCase):
    """The diagnostic firmware and all others."""

    def test_only_one_build_sends(self):
        ini = read_ini()
        builds = [s[4:] for s in ini.sections() if s.startswith("env:")]
        sending = [b for b in builds if f"{FLAG}=1" in effective_defines(ini, b)]
        self.assertEqual(sending, [BUILD])

    def test_no_code_without_the_flag(self):
        text = (ROOT / "src/MiniDiag.cpp").read_text(encoding="utf-8")
        code = [line for line in without_flag(text)
                if line.strip() and not line.startswith(("//", "#include"))]
        self.assertEqual(code, [])

    def test_uses_are_inside_the_flag(self):
        for path in sorted((ROOT / "src").rglob("*")):
            if path.suffix not in (".cpp", ".h") or path.name in OWN:
                continue
            lines = without_flag(path.read_text(encoding="utf-8"))
            used = [line for line in lines if USES.search(line.split("//")[0])]
            with self.subTest(file=path.name):
                self.assertEqual(used, [])

    def test_report_makes_room(self):
        """Before the check of the memory a report closes the connection to
        AIDA64, as a download does; otherwise it may never be sent."""
        text = (ROOT / "src/MiniClient.cpp").read_text(encoding="utf-8")
        code = text.split("void sendDiag(", 1)[1].split("\n}\n", 1)[0]
        self.assertLess(0, code.find("aida64MakeWay("))
        self.assertLess(code.find("aida64MakeWay("), code.find("admitTls("))

    def test_not_a_release(self):
        files = [*sorted((ROOT / "firmware").glob("*.json")),
                 ROOT / "tools/build_release_set.py", ROOT / "tools/build_names.py",
                 ROOT / "src/UpdateBuilds.h", ROOT / "src/web/update_builds.js"]
        for path in files:
            with self.subTest(file=path.name):
                self.assertNotIn("diag", path.read_text(encoding="utf-8").lower())


if __name__ == "__main__":
    unittest.main()
