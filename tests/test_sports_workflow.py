#!/usr/bin/env python3
"""Checks that the sports collector never loses published files (#360).

Runs two steps of .github/workflows/sports-events.yml, as they are
written there, against a local repository that stands in for GitHub:
- the branch "sports-data" is there: its files stay, new ones replace
  those of the same name;
- there is no such branch yet: the first run starts empty;
- the repository cannot be reached: the job stops and publishes nothing.
Nothing leaves this computer.
Run: python3 tests/test_sports_workflow.py
"""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_ci_checkout import git, step_script

WORKFLOW = Path(__file__).resolve().parents[1] / ".github" / "workflows" / "sports-events.yml"
READ = "name: Get the published files"
PUBLISH = "name: Publish the files"
REPOSITORY = "owner/name"
TOKEN = "test-token"
ADDRESSES = ("https://github.com/", f"https://x-access-token:{TOKEN}@github.com/")


class PublishedFilesTests(unittest.TestCase):
    """Each simulated job runs in a folder of its own."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.server = self.root / "server"
        self.remote = self.server / f"{REPOSITORY}.git"
        self.remote.mkdir(parents=True)
        git(self.remote, "init", "--quiet", "--bare", "--object-format=sha256")
        self.jobs = 0

    def environment(self, folder):
        """The variables of a job; git finds GitHub in the local folder."""
        env = dict(os.environ, GITHUB_REPOSITORY=REPOSITORY, GITHUB_TOKEN=TOKEN,
                   GITHUB_STEP_SUMMARY=str(folder / "summary"),
                   GIT_CONFIG_COUNT=str(len(ADDRESSES)))
        for number, address in enumerate(ADDRESSES):
            env[f"GIT_CONFIG_KEY_{number}"] = f"url.{self.server}/.insteadOf"
            env[f"GIT_CONFIG_VALUE_{number}"] = address
        return env

    def step(self, folder, name):
        """Run one step as GitHub does; True when it worked."""
        done = subprocess.run(["bash", "-e", "-o", "pipefail", "-c", step_script(WORKFLOW, name)],
                              cwd=folder, env=self.environment(folder), check=False,
                              capture_output=True, text=True)
        return done.returncode == 0

    def job(self, collected):
        """One run that could make only the files `collected` (name: text).
        A failed step ends the run, as on GitHub. True when it published."""
        self.jobs += 1
        folder = self.root / f"job{self.jobs}"
        folder.mkdir()
        if not self.step(folder, READ):
            return False
        for name, text in collected.items():
            (folder / "publish" / name).write_text(text, encoding="utf-8")
        return self.step(folder, PUBLISH)

    def published(self):
        """The files of the branch, by name."""
        names = git(self.remote, "ls-tree", "--name-only", "sports-data").split()
        return {name: git(self.remote, "show", f"sports-data:{name}") for name in names}

    def test_first_run_starts_empty(self):
        self.assertTrue(self.job({"sports.json": "1"}))
        self.assertEqual(self.published(), {"sports.json": "1"})

    def test_missing_file_stays_as_published(self):
        self.assertTrue(self.job({"sports.json": "1", "f1-tables.json": "1"}))
        self.assertTrue(self.job({"sports.json": "2"}))
        self.assertEqual(self.published(), {"sports.json": "2", "f1-tables.json": "1"})
        self.assertEqual(git(self.remote, "rev-list", "--count", "sports-data"), "1")

    def test_lost_connection_changes_nothing(self):
        self.assertTrue(self.job({"sports.json": "1", "f1-tables.json": "1"}))
        away = self.server / "away"
        self.remote.rename(away)          # GitHub cannot be reached
        folder = self.root / "lost"
        folder.mkdir()
        self.assertFalse(self.step(folder, READ))
        away.rename(self.remote)
        self.assertEqual(self.published(), {"sports.json": "1", "f1-tables.json": "1"})


if __name__ == "__main__":
    unittest.main()
