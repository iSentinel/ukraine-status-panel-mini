#!/usr/bin/env python3
"""Run every browser test of the settings page (tests/*.cjs).

Each test opens the real page (src/webui.html) in a headless Chromium
browser and answers its requests with made-up data, so no panel and no
internet are needed. A test that fails, runs too long, or an empty run
fails the whole run. The CI job "Web page tests" runs this script.

First, once in the project folder:
    npm ci                                    # installs playwright-core
    npx playwright-core install --with-deps --only-shell chromium

Examples:
    python3 tools/run_web_tests.py
    python3 tools/run_web_tests.py --page /tmp/webui.html --timeout 600
    python3 tools/run_web_tests.py --help

Needs: Python 3.8+, loguru (pip install loguru), Node.js 20+.
"""

import argparse
import os
import signal
import subprocess
import sys
from pathlib import Path

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests"
# The slowest test (place search) takes about 30 s; this leaves room for a
# slow CI computer but still stops a test that hangs.
DEFAULT_TIMEOUT = 300


def run_node(script, page, timeout):
    """Run one test file with Node.js and return (exit code, output).

    The test runs in its own process group: when it takes too long, the
    whole group is stopped, so no Chromium browser it started is left
    running. The exit code is None when the time ran out.
    """
    env = dict(os.environ, WEBUI_HTML=str(page))
    with subprocess.Popen(
        ["node", str(script)],
        cwd=ROOT,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        start_new_session=True,
    ) as proc:
        try:
            output, _ = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            output, _ = proc.communicate()
            return None, output
    return proc.returncode, output


def run_test(script, page, timeout):
    """Run one browser test; True when it passed."""
    code, output = run_node(script, page, timeout)
    if code is None:
        logger.error("{} took longer than {} s", script.name, timeout)
        return False
    if code:
        # Only the end of the output: the failed check is printed last
        logger.error("{} failed:\n{}", script.name, output[-3000:])
        return False
    logger.info("{}: passed", script.name)
    return True


def positive_int(text):
    """Read a whole number above zero for --timeout."""
    value = int(text)
    if value <= 0:
        raise argparse.ArgumentTypeError("must be above zero")
    return value


def main():
    """Run all browser tests; exit with 1 when any fails or none ran."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument(
        "--page",
        type=Path,
        default=ROOT / "src" / "webui.html",
        help="settings page to test (default: src/webui.html)",
    )
    parser.add_argument(
        "--timeout",
        type=positive_int,
        default=DEFAULT_TIMEOUT,
        help=f"seconds one test may run (default: {DEFAULT_TIMEOUT})",
    )
    parser.add_argument(
        "--tests",
        type=Path,
        default=TESTS,
        help="folder with the *.cjs tests (default: tests/)",
    )
    args = parser.parse_args()
    tests = sorted(args.tests.glob("*.cjs"))
    if not tests:
        logger.error("no browser tests found in {}", args.tests)
        sys.exit(1)
    if not (ROOT / "node_modules" / "playwright-core").is_dir():
        logger.error("playwright-core is missing: run 'npm ci' in {}", ROOT)
        sys.exit(1)
    page = args.page.resolve()
    results = [run_test(t, page, args.timeout) for t in tests]
    failed = results.count(False)
    if failed:
        logger.error("{} of {} browser tests failed", failed, len(results))
        sys.exit(1)
    logger.success("all {} browser tests passed", len(results))


if __name__ == "__main__":
    main()
