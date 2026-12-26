"""Checks of the fuel price publisher (tools/publish_fuel_prices.py).

No site is read and nothing is pushed. Run:
python3 tests/test_publish_fuel_prices.py
"""
import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import publish_fuel_prices as publisher

publisher.logger.remove()   # the checks need no log lines


class SummaryTests(unittest.TestCase):
    def test_warning_only_when_published_average_is_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            summary = folder / "summary"
            for present in (False, True):
                if present:
                    (folder / publisher.AVERAGE_FILE_NAME).write_text("{}", encoding="utf-8")
                summary.write_text("", encoding="utf-8")
                with mock.patch.dict(os.environ, {"GITHUB_STEP_SUMMARY": str(summary)}), \
                        mock.patch("builtins.print") as output:
                    publisher.add_to_summary(folder)
                self.assertEqual(output.called, not present)
                self.assertEqual("Warning" in summary.read_text(encoding="utf-8"), not present)


class AddressTests(unittest.TestCase):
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


def git_out(folder, *words):
    """What one git command in `folder` prints."""
    return subprocess.run(["git", "-C", str(folder), *words], check=True,
                          capture_output=True, text=True).stdout.strip()


class ProvenanceTests(unittest.TestCase):
    def test_identifies_ci_and_local_publishers(self):
        revision = "a" * 64
        for flag, expected in (("true", "github-actions"), ("false", "local")):
            with mock.patch.dict(os.environ, {"GITHUB_ACTIONS": flag}), \
                    mock.patch.object(publisher, "git", return_value=revision):
                self.assertEqual(publisher.publisher_provenance(),
                                 f"Publisher: {expected}\nCheckout: {revision}")

    def test_missing_or_invalid_checkout_is_unknown(self):
        with mock.patch.object(publisher, "git", side_effect=publisher.GitError("missing")):
            self.assertIn("Checkout: unknown", publisher.publisher_provenance())
        with mock.patch.object(publisher, "git", return_value="not-a-sha"):
            self.assertIn("Checkout: unknown", publisher.publisher_provenance())


class CommitTests(unittest.TestCase):
    def test_one_commit_with_the_file(self):
        with tempfile.TemporaryDirectory() as parent:
            folder = Path(parent) / "data"
            publisher.start_repository(folder)
            (folder / "fuel.json").write_text('{"v":1}\n', encoding="utf-8")
            publisher.commit(folder, "2026-12-15T01:17Z")

            self.assertEqual(git_out(folder, "rev-parse", "--show-object-format"), "sha256")
            self.assertEqual(git_out(folder, "rev-parse", "--abbrev-ref", "HEAD"), "fuel-data")
            self.assertEqual(git_out(folder, "rev-list", "--count", "HEAD"), "1")
            self.assertEqual(git_out(folder, "ls-files"), "fuel.json")
            self.assertEqual(git_out(folder, "log", "-1", "--format=%s"),
                             "Fuel prices of 2026-12-15T01:17Z")
            body = git_out(folder, "log", "-1", "--format=%b")
            self.assertIn("Publisher:", body)
            self.assertIn("Checkout:", body)

    def test_failed_git_command_does_not_name_the_address(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(publisher.GitError) as caught:
                publisher.git(folder, "push", "--quiet",
                              "https://x-access-token:secret@example.invalid/x.git", "main")
            self.assertNotIn("secret", str(caught.exception))

    def test_slow_git_command_does_not_name_the_address(self):
        slow = subprocess.TimeoutExpired(["git", "push", "https://secret@x"], 1)
        with mock.patch.object(publisher.subprocess, "run", side_effect=slow):
            with self.assertRaises(publisher.GitError) as caught:
                publisher.git(".", "push", "https://secret@x")
        self.assertNotIn("secret", str(caught.exception))
        self.assertIsNone(caught.exception.__cause__)


class TwoPublishersTests(unittest.TestCase):
    """Two computers publish to one branch; a local repository stands in
    for GitHub, so nothing leaves this computer."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.work = Path(self.folder.name)
        self.remote = str(self.work / "remote.git")
        subprocess.run(["git", "init", "--quiet", "--bare", "--object-format=sha256",
                        self.remote], check=True)
        self.now = int(time.time())
        self.count = 0

    def record(self, age_sec, a95=8000):
        """One chain read `age_sec` seconds ago."""
        return {"t": self.now - age_sec, "a95": a95}

    def prepare(self, fresh):
        """A new folder with the commit one publisher wants to push."""
        self.count += 1
        folder = self.work / f"run{self.count}"
        return folder, publisher.prepare(folder, self.remote, fresh)

    def publish(self, fresh, average=None):
        """One whole round of a publisher that has just read `fresh` (the
        chains) and `average` (the average prices, None: not read)."""
        args = publisher.parse_args(["--repo", "owner/name", "--remote", self.remote])
        self.count += 1
        work = self.work / f"round{self.count}"
        work.mkdir()
        with mock.patch.object(publisher, "collect", return_value=fresh), \
                mock.patch.object(publisher, "collect_average", return_value=average or {}), \
                mock.patch.object(publisher, "RETRY_PAUSE_SEC", (0, 0)):
            return publisher.publish(args, work)

    def published(self, name="fuel.json"):
        """The records of the file `name` the branch holds now."""
        text = git_out(self.remote, "show", f"fuel-data:{name}")
        return json.loads(text)["n"]

    def published_files(self):
        """The names of the files the branch holds now."""
        return git_out(self.remote, "ls-tree", "--name-only", "fuel-data").split()

    def test_first_publication_and_the_next(self):
        self.assertEqual(self.publish({"okko": self.record(60)}), 0)
        self.assertEqual(self.publish({"klo": self.record(0)}), 0)
        # okko could not be read the second time: it keeps its record.
        self.assertEqual(self.published(),
                         {"okko": self.record(60), "klo": self.record(0)})
        self.assertEqual(git_out(self.remote, "rev-list", "--count", "fuel-data"), "1")

    def test_stale_push_is_refused(self):
        self.publish({"wog": self.record(600), "okko": self.record(600)})
        # The slow publisher fetches the branch, cannot read wog and keeps
        # its old record ...
        slow, expected = self.prepare({"okko": self.record(30)})
        # ... the other one publishes a new wog in the meantime ...
        self.publish({"wog": self.record(20, a95=8100)})
        # ... so the push of the slow one must not go through.
        self.assertFalse(publisher.push(slow, self.remote, expected))
        self.assertEqual(self.published()["wog"], self.record(20, a95=8100))

    def test_refused_round_merges_again(self):
        self.publish({"wog": self.record(600), "okko": self.record(600)})
        real_prepare = publisher.prepare
        calls = []

        def prepare_with_a_rival(folder, remote, fresh, average=None):
            """Before the first push another publisher gets in."""
            expected = real_prepare(folder, remote, fresh, average)
            if not calls:
                calls.append(1)
                rival = self.work / "rival"
                real_prepare(rival, remote, {"wog": self.record(20, a95=8100)})
                subprocess.run(["git", "-C", str(rival), "push", "--quiet", "--force",
                                remote, "fuel-data"], check=True)
            return expected

        with mock.patch.object(publisher, "prepare", prepare_with_a_rival):
            self.assertEqual(self.publish({"okko": self.record(30, a95=8200)}), 0)
        self.assertEqual(self.published(), {"wog": self.record(20, a95=8100),
                                            "okko": self.record(30, a95=8200)})

    def test_first_publication_does_not_replace_another(self):
        slow, expected = self.prepare({"okko": self.record(30)})
        self.assertEqual(expected, "")
        self.publish({"wog": self.record(20)})
        self.assertFalse(publisher.push(slow, self.remote, expected))
        self.assertEqual(self.published(), {"wog": self.record(20)})

    def test_unreachable_remote_publishes_nothing(self):
        self.publish({"wog": self.record(600)})
        before = git_out(self.remote, "rev-parse", "fuel-data")
        args = publisher.parse_args(["--repo", "owner/name",
                                     "--remote", str(self.work / "missing.git")])
        with mock.patch.object(publisher, "collect", return_value={"okko": self.record(0)}):
            with self.assertRaises(publisher.GitError):
                publisher.publish(args, self.work)
        self.assertEqual(git_out(self.remote, "rev-parse", "fuel-data"), before)

    def test_broken_published_file_is_not_used(self):
        self.publish({"wog": self.record(600)})
        broken, _ = self.prepare({})
        (broken / "fuel.json").write_text("not a file of prices\n", encoding="utf-8")
        subprocess.run(["git", "-C", str(broken), "-c", "user.name=x", "-c",
                        "user.email=x@x", "commit", "--quiet", "-am", "broken"], check=True)
        subprocess.run(["git", "-C", str(broken), "push", "--quiet", "--force",
                        self.remote, "fuel-data"], check=True)
        self.assertEqual(self.publish({"okko": self.record(0)}), 0)
        self.assertEqual(self.published(), {"okko": self.record(0)})

    def test_dry_run_pushes_nothing(self):
        args = publisher.parse_args(["--repo", "owner/name", "--remote", self.remote,
                                     "--dry-run"])
        with mock.patch.object(publisher, "collect", return_value={"okko": self.record(0)}):
            self.assertEqual(publisher.publish(args, self.work), 0)
        self.assertEqual(git_out(self.remote, "for-each-ref"), "")

    def test_nothing_read_publishes_nothing(self):
        self.assertEqual(self.publish(None), 1)
        self.assertEqual(git_out(self.remote, "for-each-ref"), "")

    def test_success_logs_the_published_commit_and_files(self):
        with mock.patch.object(publisher.logger, "success") as success:
            self.assertEqual(self.publish({"wog": self.record(0)},
                                          {"ua": self.record(0)}), 0)
        head = git_out(self.remote, "rev-parse", "fuel-data")
        self.assertEqual(success.call_args.args[-2:],
                         (head, "fuel-average.json, fuel.json"))

    def test_average_is_a_file_of_its_own(self):
        self.publish({"wog": self.record(0)}, {"ua": self.record(0, a95=8165)})
        self.assertEqual(self.published_files(), ["fuel-average.json", "fuel.json"])
        # The average never goes into the file of the chains ...
        self.assertEqual(self.published(), {"wog": self.record(0)})
        self.assertEqual(self.published("fuel-average.json"),
                         {"ua": self.record(0, a95=8165)})
        # ... and its file names the source, as the licence asks.
        text = git_out(self.remote, "show", "fuel-data:fuel-average.json")
        self.assertEqual(json.loads(text)["src"], "AZS24 (azs24.com.ua), CC BY 4.0")

    def test_average_not_read_keeps_the_published_one(self):
        self.publish({"wog": self.record(0)}, {"ua": self.record(600, a95=8165)})
        self.publish({"wog": self.record(0)})
        self.assertEqual(self.published("fuel-average.json"),
                         {"ua": self.record(600, a95=8165)})

    def test_failed_read_at_night_keeps_the_average(self):
        # The run of 2026-12-24, 00:28 UTC: the average of the day before
        # was 24.5 hours old by its own time, the start of its day (#130).
        # A chain of that age is dropped. The average stays, with its old
        # time, until its day is no longer current.
        for hours in (71.9, 24.5):
            with self.subTest(hours=hours):
                old = self.record(int(hours * 3600), a95=7652)
                self.publish({"wog": self.record(0), "okko": old}, {"ua": old})
                self.publish({"wog": self.record(0)})
                self.assertEqual(self.published("fuel-average.json"), {"ua": old})
                self.assertEqual(self.published(), {"wog": self.record(0)})

    def test_old_average_is_dropped(self):
        # The published average is no longer current; this round cannot
        # read a new one, so the file of the average goes away.
        self.publish({"wog": self.record(0)}, {"ua": self.record(72 * 3600)})
        self.publish({"wog": self.record(0)})
        self.assertEqual(self.published_files(), ["fuel.json"])

    def test_average_alone_keeps_the_chains_as_they_are(self):
        self.publish({"wog": self.record(600)}, {"ua": self.record(600, a95=8000)})
        before = git_out(self.remote, "show", "fuel-data:fuel.json")
        # No chain is read now, but a fresh average is: the run still
        # fails (code 1), yet the average is renewed ...
        self.assertEqual(self.publish(None, {"ua": self.record(0, a95=8165)}), 1)
        self.assertEqual(self.published("fuel-average.json"),
                         {"ua": self.record(0, a95=8165)})
        # ... and fuel.json is the same text, byte for byte, in the one commit.
        self.assertEqual(git_out(self.remote, "show", "fuel-data:fuel.json"), before)
        self.assertEqual(git_out(self.remote, "rev-list", "--count", "fuel-data"), "1")

    def test_average_alone_on_a_new_branch(self):
        self.assertEqual(self.publish(None, {"ua": self.record(0)}), 1)
        self.assertEqual(self.published_files(), ["fuel-average.json"])

    def test_average_alone_with_a_broken_chain_file(self):
        self.publish({"wog": self.record(600)})
        broken, _ = self.prepare({})
        (broken / "fuel.json").write_text("not a file of prices\n", encoding="utf-8")
        subprocess.run(["git", "-C", str(broken), "-c", "user.name=x", "-c",
                        "user.email=x@x", "commit", "--quiet", "-am", "broken"], check=True)
        subprocess.run(["git", "-C", str(broken), "push", "--quiet", "--force",
                        self.remote, "fuel-data"], check=True)
        self.assertEqual(self.publish(None, {"ua": self.record(0)}), 1)
        # A broken file of the chains is not published again.
        self.assertEqual(self.published_files(), ["fuel-average.json"])

    def test_nothing_fresh_changes_nothing(self):
        # The published average is kept only beside fresh chains: with
        # neither chains nor a fresh average the branch stays untouched.
        self.publish({"wog": self.record(0)}, {"ua": self.record(0)})
        before = git_out(self.remote, "rev-parse", "fuel-data")
        self.assertEqual(self.publish(None, None), 1)
        self.assertEqual(git_out(self.remote, "rev-parse", "fuel-data"), before)

    def test_dry_run_with_the_average_alone(self):
        args = publisher.parse_args(["--repo", "owner/name", "--remote", self.remote,
                                     "--dry-run"])
        with mock.patch.object(publisher, "collect", return_value=None), \
                mock.patch.object(publisher, "collect_average",
                                  return_value={"ua": self.record(0)}):
            self.assertEqual(publisher.publish(args, self.work), 1)
        self.assertEqual(git_out(self.remote, "for-each-ref"), "")

    def test_average_collector_failure_gives_no_records(self):
        with mock.patch.object(publisher, "collect", return_value=None):
            self.assertEqual(publisher.collect_average(self.work), {})


if __name__ == "__main__":
    unittest.main()
