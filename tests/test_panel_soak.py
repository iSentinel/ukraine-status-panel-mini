#!/usr/bin/env python3
"""Command line checks of tools/panel_soak.py (no panel needed)."""
import contextlib
import io
import json
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import panel_soak  # noqa: E402
from test_service_soak import series  # noqa: E402


def run(argv):
    """Run the tool with `argv`; return (exit code, printed text)."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out), \
            contextlib.redirect_stderr(io.StringIO()):
        try:
            code = panel_soak.main(argv)
        except SystemExit as stop:
            code = stop.code
    return code, out.getvalue()


class PanelSoakTests(unittest.TestCase):
    def test_duration_rules(self):
        """Durations outside the kind's limits or steps are refused."""
        base = ["--kind", "services", "--variant", "esp8266",
                "--version", "0.6.0-rc10", "--host", "test",
                "--output", "x.jsonl"]
        for duration in ("30", "90", "3600"):
            self.assertEqual(run(base + ["--duration", duration])[0], 2)

    def test_output_needs_host(self):
        """--output without --host is refused."""
        code, _ = run(["--kind", "day", "--variant", "esp8266",
                       "--version", "0.6.0-rc10", "--review", "a",
                       "--output", "b"])
        self.assertEqual(code, 2)

    def test_review_day(self):
        """A saved full day reviews as a pass and prints the summary."""
        with TemporaryDirectory() as work:
            log = Path(work) / "day.jsonl"
            log.write_text("".join(json.dumps(r) + "\n" for r in series()))
            code, text = run(["--kind", "day", "--variant", "esp8266",
                              "--version", "0.6.0-rc10", "--review", str(log)])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(text)["status"], "OBSERVED_GATES_PASS")

    def test_missing_log(self):
        """A missing review file is a failure (exit 1), not a crash."""
        code, _ = run(["--kind", "power", "--variant", "esp8266",
                       "--version", "0.6.0-rc7", "--review", "/nonexistent"])
        self.assertEqual(code, 1)


if __name__ == "__main__":
    unittest.main()
