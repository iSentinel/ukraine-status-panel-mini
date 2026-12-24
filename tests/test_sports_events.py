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
    item = {"season": day[:4], "round": str(round_no), "raceName": name,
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


def season(*races, total=None):
    """A season list as the service answers it; `total` is the number of
    races the service says it has (default: as many as given)."""
    total = len(races) if total is None else total
    return json.dumps({"MRData": {"total": str(total), "RaceTable": {"Races": list(races)}}})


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
        item = race(5, "Test GP", "2027-05-01", "10:00:00Z",
                    SprintShootout=part("2023-04-30", "10:00:00Z"))
        self.assertEqual([k for k, _ in se.weekend_of(item)["s"]], ["sq", "race"])

    def test_name_in_plain_letters(self):
        self.assertEqual(se.weekend_of(BRAZIL)["n"], "Sao Paulo GP")
        self.assertEqual(se.short_name("Emilia Romagna Grand Prix of Something Long"),
                         "Emilia Romagna GP of Som")

    def test_session_without_time_is_left_out(self):
        item = dict(AUSTRALIA, FirstPractice={"date": "2027-03-12"},
                    SecondPractice=part("2027-03-12", None))
        self.assertEqual(len(se.weekend_of(item)["s"]), 3)

    def test_unusable_weekends(self):
        no_race_time = dict(AUSTRALIA, time=None)
        race_not_last = dict(AUSTRALIA, Qualifying=part("2027-03-15", "05:00:00Z"))
        six = dict(CHINA, SecondPractice=part("2027-03-19", "05:00:00Z"))
        same_time = dict(AUSTRALIA, Qualifying=part("2027-03-14", "04:00:00Z"))
        for item in (no_race_time, race_not_last, six, same_time,
                     dict(AUSTRALIA, raceName="東京")):
            self.assertIsNone(se.weekend_of(item))

    def test_session_of_another_type_is_refused(self):
        with self.assertRaises(se.ScheduleError):
            se.weekend_of(dict(AUSTRALIA, Qualifying="2027-03-13"))


class SeasonTests(unittest.TestCase):
    """A season list the script does not know is refused as a whole."""

    def read(self, text, year=2027):
        with tempfile.TemporaryDirectory() as pages:
            (Path(pages) / f"{year}.json").write_text(text, encoding="utf-8")
            return se.read_season(year, pages)

    def test_good_and_empty_seasons(self):
        self.assertEqual(len(self.read(season(AUSTRALIA, CHINA))), 2)
        self.assertEqual(self.read(season()), [])

    def test_bad_seasons(self):
        bad = [
            season(AUSTRALIA, total=3),                     # cut list
            season(AUSTRALIA, dict(CHINA, round="1")),      # round twice
            season(dict(AUSTRALIA, round=1)),               # round as a number
            season(dict(AUSTRALIA, round="0")),
            season(dict(AUSTRALIA, round="41")),
            season(dict(AUSTRALIA, round="x")),
            season(AUSTRALIA, dict(CHINA, round="01")),     # round 1 twice
            season(dict(AUSTRALIA, raceName=None)),
            season(dict(AUSTRALIA, date="14.03.2027")),
            season(dict(AUSTRALIA, season="2026")),         # another season
            season("Australia"),                            # not an object
            json.dumps({"MRData": {"total": "1", "RaceTable": {"Races": {}}}}),
        ]
        for text in bad:
            with self.subTest(text=text[:80]), self.assertRaises(se.ScheduleError):
                self.read(text)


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

    def test_next_race_without_time_stops_the_file(self):
        # The service does not know the start of the next race yet: the
        # script must not show the race after it as the next one.
        with self.assertRaises(se.ScheduleError):
            se.upcoming([dict(AUSTRALIA, time=None), CHINA], NOW)

    def test_race_without_time_after_the_two_is_fine(self):
        names = [w["n"] for w in se.upcoming([AUSTRALIA, CHINA, dict(BRAZIL, time=None)], NOW)]
        self.assertEqual(names, ["Australian GP", "Chinese GP"])

    def test_past_race_without_time_is_fine(self):
        old = race(1, "Old GP", "2027-01-01", None)
        self.assertEqual(len(se.upcoming([old, AUSTRALIA], NOW)), 1)

    def test_two_season_transition(self):
        # During the last race of 2027 the first race of 2028 is second.
        last = race(24, "Abu Dhabi Grand Prix", "2027-12-05", "13:00:00Z")
        first = race(1, "Australian Grand Prix", "2028-03-12", "04:00:00Z")
        during = 1828011600 + 3600   # one hour after the start of the last race
        names = [w["n"] for w in se.upcoming([first, last], during)]
        self.assertEqual(names, ["Abu Dhabi GP", "Australian GP"])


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
        self.assertEqual(data["src"], "Jolpica F1 (jolpi.ca), CC BY-NC-SA 4.0")
        self.assertEqual([w["r"] for w in data["f1"]], [1, 2])

    def test_next_season_after_the_last_race(self):
        late = 1829952000   # 2027-12-28: this season is over
        next_year = race(1, "Australian Grand Prix", "2028-03-12", "04:00:00Z")
        with tempfile.TemporaryDirectory() as pages:
            self.save(pages, {2027: season(AUSTRALIA), 2028: season(next_year)})
            code, data = self.run_script(pages, late)
        self.assertEqual(code, 0)
        self.assertEqual(data["f1"][0]["s"], [["race", 1836446400]])

    def test_unknown_next_race_writes_nothing(self):
        with tempfile.TemporaryDirectory() as pages:
            self.save(pages, {2027: season(dict(AUSTRALIA, time=None), CHINA), 2028: season()})
            code, data = self.run_script(pages)
        self.assertEqual(code, 1)
        self.assertIsNone(data)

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


class PanelRulesTests(unittest.TestCase):
    """A file the panel would refuse is never written: the last good file
    stays published (check_file(), the rules of src/MiniSports.h)."""

    OLD = "last good file\n"

    def run_over_old_file(self, races_2027):
        """Run the script over an existing file; returns (code, file text)."""
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "2027.json").write_text(season(*races_2027), encoding="utf-8")
            (Path(folder) / "2028.json").write_text(season(), encoding="utf-8")
            out = Path(folder) / "sports.json"
            out.write_text(self.OLD, encoding="utf-8")
            code = se.main(["--out", str(out), "--pages", folder, "--now", str(NOW)])
            return code, out.read_text(encoding="utf-8")

    def test_race_more_than_400_days_away(self):
        # 2028-05-14 is 431 days after NOW; the panel refuses such a time.
        far = dict(AUSTRALIA, date="2028-05-14")
        self.assertEqual(self.run_over_old_file([far, CHINA]), (1, self.OLD))

    def test_weekend_before_the_last_race(self):
        # China's first practice before the race of Australia.
        early = dict(CHINA, FirstPractice=part("2027-03-14", "03:00:00Z"))
        self.assertEqual(self.run_over_old_file([AUSTRALIA, early]), (1, self.OLD))

    def test_good_calendar_replaces_the_old_file(self):
        code, text = self.run_over_old_file([AUSTRALIA, CHINA])
        self.assertEqual(code, 0)
        self.assertNotEqual(text, self.OLD)

    def test_single_rules(self):
        good = se.upcoming([AUSTRALIA, CHINA], NOW)
        se.check_file(good, NOW)   # no error
        bad = {
            "long name": [dict(good[0], n="x" * 25)],
            "letter outside ASCII": [dict(good[0], n="São Paulo GP")],
            "round 41": [dict(good[0], r=41)],
            "unknown session": [dict(good[0], s=[["warmup", NOW + 10], ["race", NOW + 20]])],
            "race not last": [dict(good[0], s=[["race", NOW + 10], ["q", NOW + 20]])],
            "kind twice": [dict(good[0], s=[["q", NOW + 10], ["q", NOW + 20], ["race", NOW + 30]])],
            "same time": [dict(good[0], s=[["q", NOW + 10], ["race", NOW + 10]])],
            "six sessions": [dict(good[0], s=[[k, NOW + i] for i, k in
                                              enumerate(["fp1", "fp2", "fp3", "sq", "q", "race"])])],
            "three weekends": good + [dict(good[1], s=[["race", good[1]["s"][-1][1] + 99]])],
            "time 400 days back": [dict(good[0], s=[["race", NOW - se.SPAN_SEC]])],
        }
        for name, weekends in bad.items():
            with self.subTest(name), self.assertRaises(se.ScheduleError):
                se.check_file(weekends, NOW)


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
