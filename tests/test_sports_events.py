"""Checks of the sports calendar collector (tools/sports_events.py).

The season lists here are short hand-made pieces in the layout of the
Jolpica F1 service; the service is not asked. Run:
    python3 tests/test_sports_events.py
"""
import json
import sys
import tempfile
import unittest
import urllib.error
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import sports_events as se

se.logger.remove()   # the checks need no log lines

# 2027-03-10 12:00 UTC: before the first race below.
NOW = 1804680000


def part(day, clock):
    """One session of a race in the layout of the service."""
    return {"date": day, "time": clock}


def race(round_no, name, day, clock, **sessions):
    """One race of a season list; `sessions` are its other sessions."""
    item = {"season": "2027", "round": str(round_no), "raceName": name,
            "date": day, "time": clock}
    item.update(sessions)
    return item


AUSTRALIA = race(1, "Australian Grand Prix", "2027-03-14", "04:00:00Z",
                 FirstPractice=part("2027-03-12", "01:30:00Z"),
                 SecondPractice=part("2027-03-12", "05:00:00Z"),
                 ThirdPractice=part("2027-03-13", "01:30:00Z"),
                 Qualifying=part("2027-03-13", "05:00:00Z"))
CHINA = race(2, "Chinese Grand Prix", "2027-03-21", "07:00:00Z",
             FirstPractice=part("2027-03-19", "03:30:00Z"),
             SprintQualifying=part("2027-03-19", "07:30:00Z"),
             Sprint=part("2027-03-20", "03:00:00Z"),
             Qualifying=part("2027-03-20", "07:00:00Z"))
BRAZIL = race(3, "São Paulo Grand Prix", "2027-04-04", "17:00:00Z")


def season(*races):
    """A season list as the service answers it."""
    return json.dumps({"MRData": {"RaceTable": {"Races": list(races)}}})


class WeekendTests(unittest.TestCase):
    def test_usual_weekend(self):
        weekend = se.weekend_of(AUSTRALIA)
        self.assertEqual(weekend["r"], 1)
        self.assertEqual(weekend["n"], "Australian GP")
        self.assertEqual([k for k, _ in weekend["s"]], ["fp1", "fp2", "fp3", "q", "race"])
        self.assertEqual(weekend["s"][-1][1], 1804996800)   # 2027-03-14 04:00 UTC

    def test_sprint_weekend(self):
        kinds = [k for k, _ in se.weekend_of(CHINA)["s"]]
        self.assertEqual(kinds, ["fp1", "sq", "spr", "q", "race"])

    def test_old_sprint_shootout_name(self):
        item = race(5, "Test GP", "2023-05-01", "10:00:00Z",
                    SprintShootout=part("2023-04-30", "10:00:00Z"))
        self.assertEqual([k for k, _ in se.weekend_of(item)["s"]], ["sq", "race"])

    def test_name_in_plain_letters(self):
        self.assertEqual(se.weekend_of(BRAZIL)["n"], "Sao Paulo GP")
        self.assertEqual(se.short_name("Emilia Romagna Grand Prix of Something Long"),
                         "Emilia Romagna GP of Som")

    def test_session_without_time_is_left_out(self):
        item = dict(AUSTRALIA, FirstPractice={"date": "2027-03-12"})
        self.assertEqual(len(se.weekend_of(item)["s"]), 4)

    def test_unusable_weekends(self):
        no_race_time = dict(AUSTRALIA, time=None)
        race_not_last = dict(AUSTRALIA, Qualifying=part("2027-03-15", "05:00:00Z"))
        six = dict(CHINA, SecondPractice=part("2027-03-19", "05:00:00Z"))
        same_time = dict(AUSTRALIA, Qualifying=part("2027-03-14", "04:00:00Z"))
        for item in (no_race_time, race_not_last, six, same_time,
                     dict(AUSTRALIA, round="0"), dict(AUSTRALIA, round="41"),
                     dict(AUSTRALIA, round="x"), dict(AUSTRALIA, raceName="")):
            self.assertIsNone(se.weekend_of(item))


class UpcomingTests(unittest.TestCase):
    def test_next_two_in_order(self):
        names = [w["n"] for w in se.upcoming([BRAZIL, CHINA, AUSTRALIA], NOW)]
        self.assertEqual(names, ["Australian GP", "Chinese GP"])

    def test_weekend_stays_three_hours_after_race_start(self):
        race_start = 1804996800
        names = [w["n"] for w in se.upcoming([AUSTRALIA, CHINA], race_start + 3 * 3600 - 1)]
        self.assertEqual(names[0], "Australian GP")
        names = [w["n"] for w in se.upcoming([AUSTRALIA, CHINA], race_start + 3 * 3600)]
        self.assertEqual(names, ["Chinese GP"])

    def test_season_over(self):
        self.assertEqual(se.upcoming([AUSTRALIA], NOW + 365 * 86400), [])


class FileTests(unittest.TestCase):
    def run_script(self, pages, now=NOW):
        """Run the script on saved answers; returns (exit code, file or None)."""
        with tempfile.TemporaryDirectory() as folder:
            out = Path(folder) / "sports.json"
            code = se.main(["--out", str(out), "--pages", str(pages), "--now", str(now)])
            return code, (json.loads(out.read_text()) if out.exists() else None)

    def save(self, folder, answers):
        for year, text in answers.items():
            (Path(folder) / f"{year}.json").write_text(text, encoding="utf-8")

    def test_file_of_two_seasons(self):
        with tempfile.TemporaryDirectory() as pages:
            self.save(pages, {2027: season(AUSTRALIA, CHINA, BRAZIL), 2028: season()})
            code, data = self.run_script(pages)
        self.assertEqual(code, 0)
        self.assertEqual(data["v"], 1)
        self.assertEqual(data["t"], NOW)
        self.assertEqual([w["r"] for w in data["f1"]], [1, 2])

    def test_next_season_after_the_last_race(self):
        late = 1829952000   # 2027-12-28: this season is over
        next_year = race(1, "Australian Grand Prix", "2028-03-12", "04:00:00Z")
        with tempfile.TemporaryDirectory() as pages:
            self.save(pages, {2027: season(AUSTRALIA), 2028: season(next_year)})
            code, data = self.run_script(pages, late)
        self.assertEqual(code, 0)
        self.assertEqual(data["f1"][0]["s"], [["race", 1836446400]])

    def test_failed_season_writes_nothing(self):
        with tempfile.TemporaryDirectory() as pages:
            self.save(pages, {2027: season(AUSTRALIA), 2028: "not json"})
            code, data = self.run_script(pages)
        self.assertEqual(code, 1)
        self.assertIsNone(data)

    def test_sample_file_of_the_panel_test(self):
        # tests/test_sports.cpp reads this file with the panel's own reader.
        sample = Path(__file__).with_name("sports_sample.json").read_text(encoding="utf-8")
        weekends = se.upcoming([AUSTRALIA, CHINA, BRAZIL], NOW)
        self.assertEqual(se.file_text(weekends, NOW), sample)

    def test_file_stays_small(self):
        weekends = se.upcoming([AUSTRALIA, CHINA], NOW)
        self.assertLess(len(se.file_text(weekends, NOW)), 2048)   # kBodyMax of the panel


class NetworkTests(unittest.TestCase):
    def test_service_gets_its_name_and_limit(self):
        with mock.patch.object(se, "download", return_value=season(AUSTRALIA)) as fake:
            self.assertEqual(len(se.read_season(2027)), 1)
        fake.assert_called_once_with(
            "https://api.jolpi.ca/ergast/f1/2027/races.json?limit=100",
            se.MAX_ANSWER_BYTES, se.USER_AGENT)

    def test_unreachable_service(self):
        error = urllib.error.URLError("no route")
        with mock.patch.object(se, "download", side_effect=error):
            self.assertIsNone(se.collect(NOW))


if __name__ == "__main__":
    unittest.main()
