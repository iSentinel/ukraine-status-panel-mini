#!/usr/bin/env python3
"""Checks that CI tests the exact commit of its run (review A06).

Runs the shared "Get the exact commit of this run" step of
.github/workflows/ci.yml, as it is written there, against a local SHA-256
repository whose branch moves between two simulated jobs:
- the branch still points at the commit: that commit is checked out;
- the branch moved on to a newer commit: the old commit is checked out,
  never the new tip;
- the branch was replaced and the commit is gone: the job fails.
Run: python3 tests/test_ci_checkout.py
"""
import os
import re
import subprocess
import tempfile
import textwrap
import unittest
from pathlib import Path

CI = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "ci.yml"
REF = "refs/heads/feature"


def step_script(workflow, mark):
    """Return the shell text of the step of the file `workflow` that has
    the text `mark` in its first line."""
    lines = workflow.read_text(encoding="utf-8").splitlines()
    start = next(i for i, line in enumerate(lines) if mark in line)
    run = next(i for i in range(start, len(lines))
               if lines[i].strip() == "run: |")
    indent = len(lines[run]) - len(lines[run].lstrip())
    body = []
    for line in lines[run + 1:]:
        if line.strip() and len(line) - len(line.lstrip()) <= indent:
            break
        body.append(line)
    return textwrap.dedent("\n".join(body))


def checkout_script():
    """Return the shell text of the step marked "&get-code" in ci.yml."""
    return step_script(CI, "&get-code")


def git(folder, *args):
    """Run git in `folder` and return its output."""
    return subprocess.run(["git", "-C", str(folder), *args], check=True,
                          capture_output=True, text=True).stdout.strip()


class CheckoutTests(unittest.TestCase):
    """Each simulated job checks out its own commit or fails."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.origin, self.work = root / "origin.git", root / "work"
        git(root, "init", "--quiet", "--bare", "--object-format=sha256", str(self.origin))
        git(root, "init", "--quiet", "--object-format=sha256", str(self.work))
        git(self.work, "config", "user.email", "ci@example.invalid")
        git(self.work, "config", "user.name", "CI test")
        git(self.work, "remote", "add", "origin", str(self.origin))
        self.first = self.commit("first")
        self.jobs = 0

    def tearDown(self):
        self.tmp.cleanup()

    def commit(self, text, force=False):
        """Commit one file, push it to the branch and return its id."""
        (self.work / "file.txt").write_text(text)
        git(self.work, "add", "file.txt")
        git(self.work, "commit", "--quiet", "-m", text)
        git(self.work, "push", "--quiet", *(["--force"] if force else []),
            "origin", f"HEAD:{REF}")
        return git(self.work, "rev-parse", "HEAD")

    def job(self, sha):
        """Run the checkout step in a fresh folder; return (code, folder)."""
        self.jobs += 1
        folder = Path(self.tmp.name, f"job{self.jobs}")
        folder.mkdir()
        env = dict(os.environ, REPO_URL=str(self.origin), GITHUB_REF=REF,
                   GITHUB_SHA=sha)
        result = subprocess.run(["bash", "-e", "-o", "pipefail", "-c", checkout_script()],
                                cwd=folder, env=env, capture_output=True, text=True)
        return result.returncode, folder

    def test_script_found(self):
        self.assertIn('checkout --quiet --detach "$GITHUB_SHA"', checkout_script())
        self.assertTrue(re.fullmatch(r"[0-9a-f]{64}", self.first))

    def test_same_commit(self):
        code, folder = self.job(self.first)
        self.assertEqual(code, 0)
        self.assertEqual(git(folder, "rev-parse", "HEAD"), self.first)

    def test_branch_moved_on(self):
        newer = self.commit("second")
        code, folder = self.job(self.first)
        self.assertEqual(code, 0)
        self.assertEqual(git(folder, "rev-parse", "HEAD"), self.first)
        self.assertNotEqual(git(folder, "rev-parse", "HEAD"), newer)

    def test_commit_gone(self):
        git(self.work, "checkout", "--quiet", "--orphan", "other")
        self.commit("replacement", force=True)
        git(self.origin, "reflog", "expire", "--expire=now", "--all")
        git(self.origin, "gc", "--quiet", "--prune=now")
        code, folder = self.job(self.first)
        self.assertNotEqual(code, 0)
        with self.assertRaises(subprocess.CalledProcessError):
            git(folder, "rev-parse", "--verify", "HEAD")


if __name__ == "__main__":
    unittest.main()
