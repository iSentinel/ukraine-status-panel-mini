#!/usr/bin/env python3
"""Check how the published builds get the smaller settings page.

1. tools/webui_minify.py takes terser and clean-css-cli only from
   node_modules and only in the versions of package.json; otherwise it
   stops and says what to do.
2. A build without USP_WEBUI_MINIFY=1 needs neither Node.js nor the tools.
3. tools/build_release_set.py switches the smaller page on for every image,
   and refuses an image that holds another page.

Run: python3 tests/test_webui_minify.py (no Node.js, device or network).
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import build_release_set as release  # noqa: E402
import webui_minify  # noqa: E402


def fake_project(folder, installed):
    """A project that asks for terser 5.39.0 and has `installed` (or None)."""
    root = Path(folder)
    (root / "package.json").write_text(
        json.dumps({"devDependencies": {"terser": "5.39.0"}}), encoding="utf-8")
    if installed:
        package = root / "node_modules" / "terser"
        package.mkdir(parents=True)
        (package / "package.json").write_text(
            json.dumps({"version": installed}), encoding="utf-8")
        program = root / "node_modules" / ".bin" / "terser"
        program.parent.mkdir()
        program.write_text("#!/bin/sh\n", encoding="utf-8")
        program.chmod(0o755)
    return root


class Tools(unittest.TestCase):
    """Where the two programs come from."""

    def test_exact_version_only(self):
        """The version of package.json is taken, any other is refused."""
        with tempfile.TemporaryDirectory() as folder:
            root = fake_project(folder, "5.39.0")
            self.assertTrue(webui_minify.tool_path("terser", root))
        for installed in ("5.40.0", None):
            with self.subTest(installed=installed), \
                    tempfile.TemporaryDirectory() as folder:
                root = fake_project(folder, installed)
                with self.assertRaisesRegex(RuntimeError, "npm ci"):
                    webui_minify.tool_path("terser", root)

    def test_versions_are_fixed(self):
        """package.json names one exact version of each package."""
        text = (ROOT / "package.json").read_text(encoding="utf-8")
        wanted = json.loads(text)["devDependencies"]
        for package in webui_minify.PACKAGES.values():
            self.assertRegex(wanted[package], r"^\d+\.\d+\.\d+$")


class LocalBuild(unittest.TestCase):
    """A build on a computer without Node.js."""

    def test_page_without_node(self):
        """The page of a build is made with an empty PATH."""
        with tempfile.TemporaryDirectory() as folder:
            code = ("import sys; sys.path.insert(0, 'tools'); import gzip_webui;"
                    f"gzip_webui.build_page([('USP_MINI_FUEL', 0)], {folder!r});"
                    "assert 'webui_minify' not in sys.modules")
            subprocess.run([sys.executable, "-c", code], cwd=ROOT, check=True,
                           env=dict(os.environ, PATH=""))
            self.assertTrue((Path(folder) / "webui_cut.h").exists())


class ReleaseSet(unittest.TestCase):
    """tools/build_release_set.py"""

    def test_build_switches_it_on(self):
        """Each image is built with USP_WEBUI_MINIFY=1."""
        done = subprocess.CompletedProcess([], 0)
        with mock.patch.object(release.subprocess, "run", return_value=done) as run:
            release.build("usp_mini_release")
        self.assertEqual(run.call_args.kwargs["env"]["USP_WEBUI_MINIFY"], "1")

    def test_other_page_is_refused(self):
        """An image with another page stops the script."""
        with mock.patch.object(release.page_builds, "check_image",
                               return_value=["wrong page"]) as check:
            with self.assertRaisesRegex(SystemExit, "wrong page"):
                release.check_page("usp_mini_release")
        self.assertTrue(check.call_args.kwargs["minify"])


if __name__ == "__main__":
    unittest.main()
