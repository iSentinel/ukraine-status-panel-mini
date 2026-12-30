"""Checks of the monobank rates file (tools/mono_rates.py and
tools/publish_mono_rates.py).

The bank is never asked and nothing leaves this computer: the answers
are made up here, and a local repository stands in for GitHub. Run:
python3 tests/test_mono_rates.py
"""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import mono_rates as rates  # noqa: E402
import publish_mono_rates as publisher  # noqa: E402

rates.logger.remove()   # the checks need no log lines

NOW = 1797480000
USD = {"currencyCodeA": 840, "currencyCodeB": 980, "date": 1797470000,
       "rateBuy": 45.06, "rateSell": 45.4442}
EUR = {"currencyCodeA": 978, "currencyCodeB": 980, "date": 1797470000,
       "rateBuy": 48.2, "rateSell": 48.8}
PLN = {"currencyCodeA": 985, "currencyCodeB": 980, "date": 1797470000,
       "rateCross": 11.25}
# Pairs the panel does not show: euro to dollar, pound to hryvnia.
OTHERS = [{"currencyCodeA": 978, "currencyCodeB": 840, "date": 1797470000,
           "rateBuy": 1.06, "rateSell": 1.08},
          {"currencyCodeA": 826, "currencyCodeB": 980, "date": 1797470000,
           "rateCross": 56.1}]


# The file for USD, EUR, PLN at NOW, byte for byte.
EXACT = (
    '[{"src":"monobank","t":1797480000,"v":1},'
    '{"currencyCodeA":840,"currencyCodeB":980,"date":1797470000,'
    '"rateBuy":45.06,"rateSell":45.4442},'
    '{"currencyCodeA":978,"currencyCodeB":980,"date":1797470000,'
    '"rateBuy":48.2,"rateSell":48.8},'
    '{"currencyCodeA":985,"currencyCodeB":980,"date":1797470000,'
    '"rateCross":11.25}]\n')


def answer(*entries):
    """The text of a bank answer with `entries` among other pairs."""
    return json.dumps([OTHERS[0], *entries, OTHERS[1]])


class PairTests(unittest.TestCase):
    """Which entries of the bank's list go into the file."""

    def test_three_pairs_in_screen_order(self):
        pairs = rates.wanted_pairs(answer(PLN, EUR, USD))
        self.assertEqual(pairs, [USD, EUR, PLN])

    def test_cross_rate_when_buy_or_sell_is_missing(self):
        half = dict(USD, rateSell=0, rateCross=45.3)
        item = rates.wanted_pairs(answer(half, EUR, PLN))[0]
        self.assertEqual(item["rateCross"], 45.3)
        self.assertNotIn("rateBuy", item)
        self.assertNotIn("rateSell", item)

    def test_unknown_keys_are_left_out(self):
        extra = dict(USD, comment="x" * 500)
        self.assertEqual(rates.wanted_pairs(answer(extra, EUR, PLN))[0], USD)

    def test_missing_pair_is_refused(self):
        with self.assertRaises(rates.PageError):
            rates.wanted_pairs(answer(USD, EUR))

    def test_pair_twice_is_refused(self):
        with self.assertRaises(rates.PageError):
            rates.wanted_pairs(answer(USD, EUR, PLN, USD))

    def test_rates_that_cannot_be_real_are_refused(self):
        for bad in (0, -1, 10001, "45.06", None, True, float("nan")):
            broken = {"currencyCodeA": 985, "currencyCodeB": 980, "rateCross": bad}
            with self.subTest(bad=bad), self.assertRaises(rates.PageError):
                rates.wanted_pairs(json.dumps([USD, EUR, broken]))

    def test_answers_that_are_not_the_list_are_refused(self):
        for text in ("", "<html>", '{"errorDescription":"Too many requests"}', "[1,2]"):
            with self.subTest(text=text), self.assertRaises(rates.PageError):
                rates.wanted_pairs(text)


class FileTests(unittest.TestCase):
    """The text of the file and its limits."""

    def test_exact_text(self):
        # The same text is read by the panel's code in tests/test_currency.cpp.
        self.assertEqual(rates.file_text([USD, EUR, PLN], NOW), EXACT)

    def test_layout(self):
        text = rates.file_text([USD, EUR, PLN], NOW)
        self.assertTrue(text.endswith("]\n"))
        self.assertEqual(text.count("\n"), 1)
        items = json.loads(text)
        self.assertEqual(items[0], {"src": "monobank", "t": NOW, "v": 1})
        self.assertEqual(items[1:], [USD, EUR, PLN])

    def test_fits_the_panel(self):
        text = rates.file_text([USD, EUR, PLN], NOW)
        self.assertLessEqual(len(text.encode("utf-8")), rates.MAX_FILE_BYTES)
        for item in json.loads(text):
            size = len(json.dumps(item, separators=(",", ":")))
            self.assertLessEqual(size, rates.MAX_ITEM_BYTES)

    def test_too_long_file_is_refused(self):
        many = [dict(USD, date=10 ** 15)] * 8
        with self.assertRaises(rates.PageError):
            rates.file_text(many, NOW)

    def test_time_of_a_file(self):
        self.assertEqual(rates.file_time(rates.file_text([USD, EUR, PLN], NOW)), NOW)
        for text in ("", "[]", "{}", "[1]", '[{"t":"5"}]', '[{"t":true}]',
                     '[{"t":-1}]', '[{"src":"monobank"}]', "<html>"):
            with self.subTest(text=text):
                self.assertEqual(rates.file_time(text), 0)

    def test_saved_answer_gives_the_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            saved = Path(tmp) / "saved.json"
            saved.write_text(answer(USD, EUR, PLN), encoding="utf-8")
            out = Path(tmp) / "monobank.json"
            self.assertEqual(rates.main(["--out", str(out), "--json", str(saved)]), 0)
            self.assertEqual(json.loads(out.read_text(encoding="utf-8"))[1:],
                             [USD, EUR, PLN])

    def test_bad_answer_writes_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            saved = Path(tmp) / "saved.json"
            saved.write_text(answer(USD), encoding="utf-8")
            out = Path(tmp) / "monobank.json"
            self.assertEqual(rates.main(["--out", str(out), "--json", str(saved)]), 1)
            self.assertFalse(out.exists())

    def test_network_error_gives_no_file(self):
        with mock.patch.object(rates, "fetch", side_effect=OSError("no network")):
            self.assertIsNone(rates.read_rates())

    def test_bank_is_asked_with_a_size_limit(self):
        with mock.patch.object(rates, "fetch",
                               return_value=(answer(USD, EUR, PLN), "200")) as asked:
            self.assertIsNotNone(rates.read_rates(now=NOW))
        asked.assert_called_once_with(rates.SOURCE_URL, rates.MAX_ANSWER_BYTES,
                                      rates.USER_AGENT)


def git_out(folder, *words):
    """What one git command in `folder` prints."""
    return subprocess.run(["git", "-C", str(folder), *words], check=True,
                          capture_output=True, text=True).stdout.strip()


class PublishTests(unittest.TestCase):
    """Publishing to the branch "rates-data" of a local repository."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.work = Path(self.folder.name)
        self.remote = str(self.work / "remote.git")
        subprocess.run(["git", "init", "--quiet", "--bare", "--object-format=sha256",
                        self.remote], check=True)
        self.real_push = publisher.push   # kept while a test replaces it
        self.saved = self.work / "saved.json"
        self.saved.write_text(answer(USD, EUR, PLN), encoding="utf-8")

    def run_publisher(self, *more):
        """One run against the local repository; returns the exit code."""
        with mock.patch.object(publisher.time, "sleep"):
            return publisher.main(["--repo", "owner/name", "--remote", self.remote,
                                   "--json", str(self.saved), *more])

    def published(self):
        """The text of the published file."""
        return git_out(self.remote, "show", f"{publisher.BRANCH}:{publisher.FILE_NAME}")

    def test_first_publication_and_the_next(self):
        self.assertEqual(self.run_publisher(), 0)
        self.assertEqual(json.loads(self.published())[1:], [USD, EUR, PLN])
        self.saved.write_text(answer(dict(USD, rateBuy=46.0), EUR, PLN), encoding="utf-8")
        first = json.loads(self.published())[0]["t"]
        # The next run is an hour later.
        with mock.patch.object(rates.time, "time", return_value=first + 3600):
            self.assertEqual(self.run_publisher(), 0)
        self.assertEqual(json.loads(self.published())[1]["rateBuy"], 46.0)
        # The branch never grows: one commit with one file.
        self.assertEqual(git_out(self.remote, "rev-list", "--count", publisher.BRANCH), "1")
        self.assertEqual(git_out(self.remote, "ls-tree", "--name-only", publisher.BRANCH),
                         publisher.FILE_NAME)
        self.assertIn("monobank rates of",
                      git_out(self.remote, "log", "-1", "--format=%s", publisher.BRANCH))

    def test_bad_answer_keeps_the_old_file(self):
        self.assertEqual(self.run_publisher(), 0)
        before = self.published()
        self.saved.write_text('{"errorDescription":"Too many requests"}', encoding="utf-8")
        self.assertEqual(self.run_publisher(), 1)
        self.assertEqual(self.published(), before)

    def test_dry_run_pushes_nothing(self):
        self.assertEqual(self.run_publisher("--dry-run"), 0)
        self.assertEqual(git_out(self.remote, "branch", "--list"), "")

    def publish_as_another(self, text, name):
        """Another computer publishes the file `text` right now."""
        other = self.work / name
        expected, _ = publisher.prepare(other, self.remote, text)
        self.assertTrue(self.real_push(other, self.remote, expected, publisher.BRANCH))

    def publish_hour_old(self):
        """The branch starts with a file collected an hour before NOW."""
        self.publish_as_another(rates.file_text([USD, EUR, PLN], NOW - 3600), "first")

    def run_with_competitor(self, competing_text):
        """One run during which another computer publishes `competing_text`
        just before the first push. Returns the exit code and the commits
        the pushes wanted to replace."""
        calls = []

        def push_after_another(folder, remote, expected, branch):
            calls.append(expected)
            if len(calls) == 1:
                self.publish_as_another(competing_text, "other")
            return self.real_push(folder, remote, expected, branch)

        with mock.patch.object(publisher, "push", side_effect=push_after_another), \
                mock.patch.object(publisher, "read_rates",
                                  return_value=rates.file_text([USD, EUR, PLN], NOW)):
            code = self.run_publisher()
        return code, calls

    def test_refused_push_keeps_newer_rates_of_another(self):
        self.publish_hour_old()
        newer = rates.file_text([dict(USD, rateBuy=47.0), EUR, PLN], NOW + 60)
        code, calls = self.run_with_competitor(newer)
        self.assertEqual(code, 0)
        self.assertEqual(len(calls), 1)          # refused once, then nothing to do
        self.assertEqual(self.published(), newer.strip())

    def test_refused_push_replaces_older_rates_of_another(self):
        self.publish_hour_old()
        older = rates.file_text([dict(USD, rateBuy=44.0), EUR, PLN], NOW - 60)
        code, calls = self.run_with_competitor(older)
        self.assertEqual(code, 0)
        self.assertEqual(len(calls), 2)
        self.assertNotEqual(calls[0], calls[1])
        self.assertEqual(json.loads(self.published())[0]["t"], NOW)

    def test_refused_push_replaces_a_broken_file_of_another(self):
        self.publish_hour_old()
        code, calls = self.run_with_competitor("[]\n")
        self.assertEqual(code, 0)
        self.assertEqual(len(calls), 2)
        self.assertEqual(json.loads(self.published())[0]["t"], NOW)

    def test_newer_rates_published_before_the_first_look_are_kept(self):
        newer = rates.file_text([dict(USD, rateBuy=47.0), EUR, PLN], NOW + 60)
        self.publish_as_another(newer, "early")
        with mock.patch.object(publisher, "push") as pushed, \
                mock.patch.object(publisher, "read_rates",
                                  return_value=rates.file_text([USD, EUR, PLN], NOW)):
            self.assertEqual(self.run_publisher(), 0)
        pushed.assert_not_called()
        self.assertEqual(self.published(), newer.strip())

    def test_same_time_is_not_published_again(self):
        same = rates.file_text([USD, EUR, PLN], NOW)
        self.publish_as_another(same, "early")
        with mock.patch.object(publisher, "push") as pushed, \
                mock.patch.object(publisher, "read_rates", return_value=same):
            self.assertEqual(self.run_publisher(), 0)
        pushed.assert_not_called()

    def test_push_that_keeps_failing_is_reported(self):
        with mock.patch.object(publisher, "push", return_value=False):
            self.assertEqual(self.run_publisher(), 1)

    def test_unreachable_remote_publishes_nothing(self):
        self.remote = str(self.work / "missing.git")
        self.assertEqual(self.run_publisher(), 1)

    def test_repository_is_needed(self):
        with mock.patch.dict(publisher.os.environ):
            publisher.os.environ.pop("GITHUB_REPOSITORY", None)
            with self.assertRaises(SystemExit):
                publisher.parse_args([])


if __name__ == "__main__":
    unittest.main()
