"""Checks of the RAM budget check (tools/check_ram_budget.py).

No firmware is built: the build output and the budget file are made here.
Run: python3 tests/test_check_ram_budget.py
"""
import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))
import check_ram_budget as crb  # noqa: E402


def build_log(ram_bytes):
    """A build output with the size lines PlatformIO prints for an ESP8266."""
    return (f"RAM:   [=====     ]  52.0% "
            f"(used {ram_bytes} bytes from 81920 bytes)\n"
            "Flash: [========= ]  88.9% "
            "(used 928183 bytes from 1044464 bytes)\n")


class VerdictTests(unittest.TestCase):
    """The RAM figure is judged against the budget."""

    def test_limits(self):
        budget = 42700
        self.assertEqual(crb.verdict(budget + 1, budget), "fail")
        self.assertEqual(crb.verdict(budget, budget), "warn")
        near = budget - crb.WARN_BYTES + 1
        self.assertEqual(crb.verdict(near, budget), "warn")
        self.assertEqual(crb.verdict(budget - crb.WARN_BYTES, budget), "ok")


class BudgetFileTests(unittest.TestCase):
    """The budget file kept in the repository is valid."""

    def test_every_budget_names_a_build(self):
        ini = (ROOT / "platformio.ini").read_text(encoding="utf-8")
        builds = set(re.findall(r"^\[env:([^\]]+)\]", ini, re.MULTILINE))
        budgets = crb.load_budgets(crb.BUDGET_FILE)
        self.assertTrue(budgets)
        for name, value in budgets.items():
            self.assertIn(name, builds)
            self.assertIsInstance(value, int)

    def test_builds_checked_in_ci_have_a_budget(self):
        # CI runs the check on these ESP8266 builds (.github/workflows/ci.yml)
        budgets = crb.load_budgets(crb.BUDGET_FILE)
        for name in ("usp_mini_release", "usp_mini_release_noshelly",
                     "usp_mini_release_nopower", "usp_mini_loader"):
            self.assertIn(name, budgets)


class ExitCodeTests(unittest.TestCase):
    """The script as CI runs it."""

    def run_tool(self, log_text, variant="usp_mini_release"):
        """Exit code of the script with a budget of 42,700 bytes."""
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / "build.log"
            budgets = Path(folder) / "budget.json"
            log.write_text(log_text, encoding="utf-8")
            budgets.write_text(json.dumps(
                {"budgets": {"usp_mini_release": 42700}}), encoding="utf-8")
            return subprocess.run(
                [sys.executable, str(TOOLS / "check_ram_budget.py"),
                 "--variant", variant, "--log", str(log),
                 "--budgets", str(budgets)],
                capture_output=True, check=False).returncode

    def test_exit_codes(self):
        self.assertEqual(self.run_tool(build_log(42588)), 0)    # 112 left
        self.assertEqual(self.run_tool(build_log(42690)), 0)    # warning only
        self.assertEqual(self.run_tool(build_log(42701)), 1)    # over budget
        self.assertEqual(self.run_tool("no sizes"), 2)          # no RAM line
        self.assertEqual(self.run_tool(build_log(1), "other"), 2)  # no budget


if __name__ == "__main__":
    unittest.main()
