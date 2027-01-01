#!/usr/bin/env python3
"""Run every browser test of the settings page (tests/*.cjs).

Each test opens the real page (src/webui.html) in a headless Chromium
browser and answers its requests with made-up data, so no panel and no
internet are needed. A test that fails, runs too long, or an empty run
fails the whole run. The CI job "Web page tests" runs this script.

With --off FLAG (or --off-all) the tests run on the page of a build that
turns those features off: the page as tools/gzip_webui.py makes it for
such a build (docs/WEB_PAGE_PARTS.md). A test that checks one of those
features says so in a line of its own, for example
"// Needs: USP_MINI_WORLD_CLOCK", and is skipped then. With --each-build
the tests run on the full page and on the page of every distinct set of
flags that a variant in platformio.ini turns off. A page on which no test
ran fails the run, as an empty test folder does.

First, once in the project folder:
    npm ci                                    # installs playwright-core
    npx playwright-core install --with-deps --only-shell chromium

Examples:
    python3 tools/run_web_tests.py
    python3 tools/run_web_tests.py --page /tmp/webui.html --timeout 600
    python3 tools/run_web_tests.py --off USP_MINI_FUEL
    python3 tools/run_web_tests.py --off-all
    python3 tools/run_web_tests.py --each-build
    python3 tools/run_web_tests.py --help

Needs: Python 3.8+, loguru (pip install loguru), Node.js 20+.
"""

import argparse
import collections
import os
import re
import signal
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from loguru import logger

import gzip_webui
import page_builds

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tests"
# A line of a test that names the features it checks:
# "// Needs: USP_MINI_FUEL, USP_MINI_SHELLY".
NEEDS = re.compile(r"^//[ \t]*Needs:(.*)$", re.MULTILINE)
# The slowest test (place search) takes about 30 s; this leaves room for a
# slow CI computer but still stops a test that hangs.
DEFAULT_TIMEOUT = 300
# Tests that run at the same time, each with a browser of its own. They
# mostly wait for the page, so one for each processor core is fine.
JOBS = os.cpu_count() or 1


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


def needed_flags(script):
    """The feature flags a test file names in its "// Needs:" lines."""
    found = NEEDS.findall(script.read_text(encoding="utf-8"))
    return {name.strip() for line in found for name in line.split(",") if name.strip()}


def build_page(off, folder, *, minify=False):
    """Write the page of a build without the parts in `off` into `folder`
    and return its path (see tools/gzip_webui.py)."""
    unknown = set(off) - gzip_webui.page_flags("webui.html")
    if unknown:
        logger.error("src/webui.html has no parts of: {}", ", ".join(sorted(unknown)))
        sys.exit(1)
    page = Path(folder) / "webui.html"
    page.write_bytes(gzip_webui.source("webui.html", frozenset(off), minify=minify))
    logger.info("page without the parts of: {}", ", ".join(sorted(off)))
    return page


# What happened on one page: tests that ran, that failed, that were skipped.
Counts = collections.namedtuple("Counts", "ran failed skipped")


def run_all(tests, page, timeout, off):
    """Run the tests on one page and count them (see Counts).

    A test that needs a feature in `off` is skipped.
    """
    chosen = []
    for test in tests:
        cut = needed_flags(test) & set(off)
        if cut:
            logger.info("{}: skipped, needs {}", test.name, ", ".join(sorted(cut)))
        else:
            chosen.append(test)
    with ThreadPoolExecutor(JOBS) as pool:
        passed = list(pool.map(lambda test: run_test(test, page, timeout), chosen))
    return Counts(len(chosen), passed.count(False), len(tests) - len(chosen))


def page_ok(counts, off):
    """True when the run on one page passed: at least one test ran and
    none failed. Says what happened either way."""
    name = "without " + ", ".join(sorted(off)) if off else "with every part"
    if not counts.ran:
        logger.error("page {}: no test ran ({} skipped)", name, counts.skipped)
        return False
    if counts.failed:
        logger.error("page {}: {} of {} browser tests failed", name, counts.failed, counts.ran)
        return False
    logger.info("page {}: {} passed, {} skipped", name, counts.ran, counts.skipped)
    return True


def positive_int(text):
    """Read a whole number above zero for --timeout."""
    value = int(text)
    if value <= 0:
        raise argparse.ArgumentTypeError("must be above zero")
    return value


def parse_args():
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--page", type=Path, default=ROOT / "src" / "webui.html",
                        help="settings page to test (default: src/webui.html)")
    parser.add_argument("--timeout", type=positive_int, default=DEFAULT_TIMEOUT,
                        help=f"seconds one test may run (default: {DEFAULT_TIMEOUT})")
    parser.add_argument("--off", action="append", default=[], metavar="FLAG",
                        help="test the page of a build with this feature flag set to 0 "
                        "(may be given more than once)")
    parser.add_argument("--off-all", action="store_true",
                        help="test the page without every part marked in src/webui.html")
    parser.add_argument("--each-build", action="store_true",
                        help="test the full page and then the page of every distinct "
                        "set of flags at 0 in platformio.ini (tools/page_builds.py)")
    parser.add_argument("--minify", action="store_true",
                        help="test generated JS/CSS-minified pages")
    parser.add_argument("--tests", type=Path, default=TESTS,
                        help="folder with the *.cjs tests (default: tests/)")
    return parser.parse_args()


def pages_to_test(args):
    """The sets of flags off to test, one page each (empty: the page given
    with --page)."""
    if args.each_build:
        return [frozenset()] + page_builds.flag_sets()
    off = set(args.off)
    if args.off_all:
        off |= gzip_webui.page_flags("webui.html")
    # A part that needs a flag that is off goes too, as in a real build. Some
    # of these features have no part of their own on the page.
    dependents = gzip_webui.with_dependents(off) & gzip_webui.page_flags("webui.html")
    return [frozenset(off | dependents)]


def main():
    """Run the browser tests; exit with 1 when any fails or a page ran none."""
    args = parse_args()
    tests = sorted(args.tests.glob("*.cjs"))
    if not tests:
        logger.error("no browser tests found in {}", args.tests)
        sys.exit(1)
    if not (ROOT / "node_modules" / "playwright-core").is_dir():
        logger.error("playwright-core is missing: run 'npm ci' in {}", ROOT)
        sys.exit(1)
    results = []
    for off in pages_to_test(args):
        with tempfile.TemporaryDirectory() as folder:
            page = (build_page(off, folder, minify=args.minify)
                    if off or args.minify else args.page.resolve())
            results.append(page_ok(run_all(tests, page, args.timeout, off), off))
    if not all(results):
        sys.exit(1)
    logger.success("browser tests passed")


if __name__ == "__main__":
    main()
