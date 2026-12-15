"""Checks of the fuel price publisher (tools/publish_fuel_prices.py).

No site is read and nothing is pushed. Run:
python3 tests/test_publish_fuel_prices.py
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import publish_fuel_prices as publisher

publisher.logger.remove()   # the checks need no log lines


class AddressTests(unittest.TestCase):
    def test_previous_file_address(self):
        self.assertEqual(
            publisher.previous_url("owner/name"),
            "https://raw.githubusercontent.com/owner/name/fuel-data/fuel.json")

    def test_push_address(self):
        self.assertEqual(publisher.remote_url("owner/name", None),
                         "https://github.com/owner/name.git")
        self.assertEqual(publisher.remote_url("owner/name", "abc"),
                         "https://x-access-token:abc@github.com/owner/name.git")

    def test_repository_is_needed(self):
        # GitHub sets GITHUB_REPOSITORY for every job; hide it, so that the
        # check behaves the same there and on a home computer.
        with mock.patch.dict(os.environ):
            os.environ.pop("GITHUB_REPOSITORY", None)
            for argv in ([], ["--repo", "name-only"], ["--repo", "a/b/c"]):
                with self.assertRaises(SystemExit):
                    publisher.parse_args(argv)
        self.assertEqual(publisher.parse_args(["--repo", "owner/name"]).repo, "owner/name")

    def test_repository_from_github(self):
        with mock.patch.dict(os.environ, {"GITHUB_REPOSITORY": "owner/name"}):
            self.assertEqual(publisher.parse_args([]).repo, "owner/name")


class CommitTests(unittest.TestCase):
    def test_one_commit_with_the_file(self):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "fuel.json").write_text('{"v":1}\n', encoding="utf-8")
            publisher.commit(folder, "2026-12-15T01:17Z")

            def git(*words):
                return subprocess.run(["git", "-C", folder, *words], check=True,
                                      capture_output=True, text=True).stdout.strip()

            self.assertEqual(git("rev-parse", "--show-object-format"), "sha256")
            self.assertEqual(git("rev-parse", "--abbrev-ref", "HEAD"), "fuel-data")
            self.assertEqual(git("rev-list", "--count", "HEAD"), "1")
            self.assertEqual(git("ls-files"), "fuel.json")
            self.assertEqual(git("log", "-1", "--format=%s"),
                             "Fuel prices of 2026-12-15T01:17Z")

    def test_failed_git_command_does_not_name_the_address(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(publisher.GitError) as caught:
                publisher.git(folder, "push", "--quiet",
                              "https://x-access-token:secret@example.invalid/x.git", "main")
            self.assertNotIn("secret", str(caught.exception))


if __name__ == "__main__":
    unittest.main()
