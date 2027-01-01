#!/usr/bin/env python3
"""Checks how tools/run_web_tests.py treats a test that fails or hangs.

The tests here are tiny Node.js scripts, not browser tests, so they need
only Node.js (no Playwright, no Chromium):
- a script that ends with exit code 0 passes, any other code fails;
- a script that runs too long fails, and the programs it started
  (like the Chromium browser of a real test) are stopped too;
- a folder without tests, or a --timeout of 0, stops the run with an error.
Run: python3 tests/test_run_web_tests.py
"""
import contextlib
import io
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import run_web_tests as runner  # noqa: E402

# A script that starts a second Node.js program, writes its process id to
# a file and then waits forever: stands for a test whose browser hangs.
HANGING = """
const {spawn} = require('node:child_process');
const child = spawn(process.execPath, ['-e', 'setInterval(() => {}, 1000)']);
require('node:fs').writeFileSync(process.argv[1] + '.pid', String(child.pid));
setInterval(() => {}, 1000);
"""


def alive(pid):
    """True while a process with this id still runs (and is not a zombie)."""
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    state = subprocess.run(["ps", "-o", "stat=", "-p", str(pid)],
                           capture_output=True, text=True).stdout
    return bool(state.strip()) and not state.startswith("Z")


class RunWebTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)
        self.page = self.folder / "page.html"
        self.page.write_text("<html></html>")

    def tearDown(self):
        self.tmp.cleanup()

    def script(self, name, text):
        """Write a test script into the temporary folder."""
        path = self.folder / name
        path.write_text(text)
        return path

    def test_pass_and_fail(self):
        good = self.script("good.cjs", "process.exit(0);")
        bad = self.script("bad.cjs", "console.log('x'); process.exit(1);")
        self.assertTrue(runner.run_test(good, self.page, 30))
        self.assertFalse(runner.run_test(bad, self.page, 30))

    def test_page_is_passed(self):
        check = self.script("page.cjs", "process.exit("
                            "process.env.WEBUI_HTML.endsWith('page.html')"
                            " ? 0 : 1);")
        self.assertTrue(runner.run_test(check, self.page, 30))

    def test_timeout_stops_children(self):
        hanging = self.script("hang.cjs", HANGING)
        start = time.monotonic()
        self.assertFalse(runner.run_test(hanging, self.page, 2))
        self.assertLess(time.monotonic() - start, 20)
        child = int(Path(str(hanging) + ".pid").read_text())
        for _ in range(50):
            if not alive(child):
                break
            time.sleep(0.1)
        self.assertFalse(alive(child), "the program the test started runs on")

    def test_skip_test_of_a_cut_feature(self):
        """A test that needs a feature left out of the page is skipped,
        the others still run and are counted."""
        needs = self.script("needs.cjs", "// Needs: USP_MINI_A, USP_MINI_B\n"
                            "process.exit(1);")
        other = self.script("other.cjs", "process.exit(1);")
        self.assertEqual(runner.needed_flags(needs), {"USP_MINI_A", "USP_MINI_B"})
        self.assertEqual(runner.needed_flags(other), set())
        mixed = runner.run_all([needs, other], self.page, 30, {"USP_MINI_B"})
        self.assertEqual(mixed, runner.Counts(ran=1, failed=1, skipped=1))
        full = runner.run_all([needs, other], self.page, 30, set())
        self.assertEqual(full, runner.Counts(ran=2, failed=2, skipped=0))

    def test_tests_run_side_by_side(self):
        """Each of the two tests waits for the file of the other one, so
        they pass only when both run at the same time."""
        scripts = [self.script(name + ".cjs", f"""
            const fs = require('node:fs');
            fs.writeFileSync(__dirname + '/{name}.txt', '');
            setInterval(() => {{
              if (fs.existsSync(__dirname + '/{other}.txt')) process.exit(0);
            }}, 20);""") for name, other in (("one", "two"), ("two", "one"))]
        with mock.patch.object(runner, "JOBS", 2):
            counts = runner.run_all(scripts, self.page, 20, set())
        self.assertEqual(counts, runner.Counts(ran=2, failed=0, skipped=0))

    def test_page_results(self):
        """Every test skipped is an empty run and fails, like a failed
        test; a page with a passed test and a skipped one passes."""
        needs = self.script("needs.cjs", "// Needs: USP_MINI_A\nprocess.exit(0);")
        good = self.script("good.cjs", "process.exit(0);")
        with contextlib.redirect_stderr(io.StringIO()):
            skipped = runner.run_all([needs], self.page, 30, {"USP_MINI_A"})
            self.assertEqual(skipped, runner.Counts(ran=0, failed=0, skipped=1))
            self.assertFalse(runner.page_ok(skipped, {"USP_MINI_A"}))
            mixed = runner.run_all([needs, good], self.page, 30, {"USP_MINI_A"})
            self.assertTrue(runner.page_ok(mixed, {"USP_MINI_A"}))
            self.assertFalse(runner.page_ok(runner.Counts(2, 1, 0), set()))

    def test_off_all_names_page_parts_only(self):
        """Without the sports screen the events go too, but they have no part
        of their own on the page: such a flag must not stop the run."""
        parts = runner.gzip_webui.page_flags("webui.html")
        for args in (["--off-all"], ["--off", "USP_MINI_SPORTS"]):
            with self.subTest(args=args):
                sys.argv = ["run_web_tests.py", *args]
                (off,) = runner.pages_to_test(runner.parse_args())
                self.assertIn("USP_MINI_SPORTS", off)
                self.assertLessEqual(off, parts)

    def test_empty_folder_and_bad_timeout(self):
        for args in (["--tests", str(self.folder)], ["--timeout", "0"]):
            with self.subTest(args=args), \
                    contextlib.redirect_stderr(io.StringIO()):
                sys.argv = ["run_web_tests.py", *args]
                with self.assertRaises(SystemExit) as stop:
                    runner.main()
                self.assertNotEqual(stop.exception.code, 0)


if __name__ == "__main__":
    unittest.main()
