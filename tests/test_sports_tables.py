"""Checks of the collector of sports tables (tools/sports_tables.py).

The answers here are short hand-made pieces in the layout of Jolpica F1 and
OpenLigaDB; the services are not asked. Run:
    python3 tests/test_sports_tables.py

With --update the two sample files in tests/samples/ that the panel's
reader is tested with (tests/test_sports_tables.cpp) are written again.
"""
import json
import sys
import tempfile
import unittest
from datetime import datetime, timezone
from pathlib import Path
from unittest import mock
from urllib.error import HTTPError

TESTS = Path(__file__).resolve().parent
sys.path.insert(0, str(TESTS.parent / "tools"))
import sports_tables as st

st.logger.remove()   # the checks need no log lines

NOW = 1800000000   # 2027-01-15 08:00 UTC
DAY = 86400


def driver(place, name, laps=58, **more):
    """One line of a race result or of the standings."""
    return {"position": str(place), "Driver": {"familyName": name}, "laps": str(laps),
            "status": "Finished", **more}


RESULTS = [driver(1, "Norris", Time={"time": "1:26:07.469"}, points="25"),
           driver(2, "Hülkenberg", Time={"time": "+12.594"}),
           driver(3, "Pérez", 57, status="Lapped")]
RACE = {"season": "2026", "raceName": "São Paulo Grand Prix", "Results": RESULTS}
TEAM = {"points": "833", "Constructor": {"name": "Haas F1 Team"}}


def answer(**content):
    """An answer of Jolpica F1."""
    return json.dumps({"MRData": content})


def f1_pages(folder, year=2026, race=RACE):
    """Saved F1 answers: season `year` with one race, the next one empty."""
    pages = {
        f"f1-{year + 1}-last-results": answer(RaceTable={"Races": []}),
        f"f1-{year + 1}-driverstandings": answer(StandingsTable={"StandingsLists": []}),
        f"f1-{year}-last-results": answer(RaceTable={"Races": [race]}),
        f"f1-{year}-driverstandings": answer(StandingsTable={"StandingsLists": [
            {"DriverStandings": [driver(1, "Norris", points="423.5")]}]}),
        f"f1-{year}-constructorstandings": answer(StandingsTable={"StandingsLists": [
            {"ConstructorStandings": [TEAM]}]}),
    }
    for name, text in pages.items():
        (Path(folder) / f"{name}.json").write_text(text, encoding="utf-8")


def match(hours, home, away, goals=None, order=1, extra=None):
    """One match of OpenLigaDB that starts `hours` from NOW."""
    start = datetime.fromtimestamp(NOW + hours * 3600, timezone.utc)
    results = []
    if goals:
        results = [{"resultName": "Halbzeit", "pointsTeam1": 0, "pointsTeam2": 0},
                   {"resultName": "Endergebnis", "pointsTeam1": goals[0], "pointsTeam2": goals[1]}]
    if extra:
        results.append({"resultName": "nach Verlängerung",
                        "pointsTeam1": extra[0], "pointsTeam2": extra[1]})
    return {"matchDateTimeUTC": start.strftime("%Y-%m-%dT%H:%M:%SZ"),
            "group": {"groupOrderID": order}, "matchIsFinished": bool(goals),
            "team1": {"teamName": home, "shortName": home[:15]},
            "team2": {"teamName": away, "shortName": away[:15]}, "matchResults": results}


SEASON = [
    match(-400, "Arsenal", "SSC Neapel", (3, 0)),
    match(-399, "Schachtar Donezk", "AC Mailand", (2, 1)),
    match(-48, "Arsenal", "AC Mailand", (1, 1), 2),
    match(-47, "SSC Neapel", "1. FC Köln", (0, 2), 2),
    match(-46, "Schachtar Donezk", "Chelsea", (0, 0), 2),
    match(-1, "Chelsea", "Arsenal", None, 3),
    match(100, "AC Mailand", "SSC Neapel", None, 3),
    match(101, "Arsenal", "1. FC Köln", None, 3),
    match(102, "Real Madrid CF", "Schachtar Donezk", None, 3),
    match(900, "Schachtar Donezk", "Arsenal", None, 9),
]


def f1_service(folder, **errors):
    """Stands in for `download`: answers from the pages in `folder`.
    `errors` are the pages the service refuses: name="f1_2027_last_results",
    the value is the HTTP code."""
    def answer_to(url, *_):
        year, what = url.split("/f1/")[1].split(".json")[0].split("/", 1)
        name = f"f1-{year}-{what.replace('/', '-')}"
        code = errors.get(name.replace("-", "_"))
        if code:
            raise HTTPError(url, code, "refused", None, None)
        return (Path(folder) / f"{name}.json").read_text(encoding="utf-8")
    return mock.patch.object(st, "download", answer_to)


class F1Tests(unittest.TestCase):
    def test_tables(self):
        """In January the tables are those of the year before."""
        with tempfile.TemporaryDirectory() as folder:
            f1_pages(folder)
            made = st.f1_file(NOW, folder)
        self.assertEqual(made["race"], {"n": "Sao Paulo GP", "rows": [
            ["Norris", "1:26:07.469"], ["Hulkenberg", "+12.594"], ["Perez", "+1 lap"]]})
        self.assertEqual(made["drivers"], {"n": "2026", "rows": [["Norris", "423.5"]]})
        self.assertEqual(made["teams"], {"n": "2026", "rows": [["Haas", "833"]]})
        self.assertIn("CC BY-NC-SA", made["src"])

    def test_new_year(self):
        """Since 1 January 2027 the service answers 404 to the last race of
        a season without one. Any other refusal keeps the old file."""
        cases = (({"f1_2027_last_results": 404}, True),
                 ({"f1_2027_last_results": 500}, False),
                 ({"f1_2027_last_results": 429}, False),
                 ({"f1_2027_last_results": 404, "f1_2027_driverstandings": 404}, False),
                 ({"f1_2027_last_results": 404, "f1_2026_last_results": 404}, False),
                 ({"f1_2027_last_results": 404, "f1_2026_driverstandings": 404}, False))
        for errors, made in cases:
            with self.subTest(errors=errors), tempfile.TemporaryDirectory() as folder:
                f1_pages(folder)
                with f1_service(folder, **errors):
                    self.assertEqual(st.write_one("f1", folder, NOW, None), made)
                self.assertEqual((Path(folder) / "f1-tables.json").exists(), made)

    def test_season_has_begun(self):
        """With standings of this year the last season is not shown again,
        and the first race of the new year is taken at once."""
        with tempfile.TemporaryDirectory() as folder:
            f1_pages(folder)
            f1_pages(folder, 2027, {**RACE, "raceName": "Australian Grand Prix"})
            with f1_service(folder):
                made = st.f1_file(NOW, None)
            self.assertEqual((made["race"]["n"], made["drivers"]["n"]), ("Australian GP", "2027"))
            with f1_service(folder, f1_2027_last_results=404):
                self.assertFalse(st.write_one("f1", folder, NOW, None))

    def test_gap(self):
        first = driver(1, "A", 58)
        self.assertEqual(st.race_gap(driver(5, "B", 56), first), "+2 laps")
        self.assertEqual(st.race_gap(driver(5, "B", 58, status="Retired"), first), "Retired")

    def test_bad_answer(self):
        """A driver without a name: no file, the others are not touched."""
        with tempfile.TemporaryDirectory() as folder:
            f1_pages(folder, race={**RACE, "Results": [driver(1, "")]})
            self.assertEqual(st.main(["--out", folder, "--pages", folder, "--now", str(NOW),
                                      "--only", "f1"]), 1)
            self.assertFalse((Path(folder) / "f1-tables.json").exists())

    def test_malformed_standings(self):
        """A part of the standings that is not what it should be."""
        for lists in ([None], [{"ConstructorStandings": [{**TEAM, "Constructor": None}]}],
                      [{"ConstructorStandings": [{**TEAM, "Constructor": {"name": None}}]}]):
            with self.subTest(lists=lists), tempfile.TemporaryDirectory() as folder:
                f1_pages(folder)
                (Path(folder) / "f1-2026-constructorstandings.json").write_text(
                    answer(StandingsTable={"StandingsLists": lists}), encoding="utf-8")
                self.assertFalse(st.write_one("f1", folder, NOW, folder))


class FootballTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.pages = Path(folder.name)

    def save(self, key, matches):
        text = json.dumps(matches)
        (self.pages / f"football-{key}.json").write_text(text, encoding="utf-8")

    def test_league(self):
        self.save("ucl", SEASON)
        made = st.league_file("ucl", NOW, self.pages)
        self.assertEqual(made["table"], {"n": "2026/27", "rows": [
            ["Arsenal", "4"], ["Shakhtar", "4"], ["1. FC Koln", "3"], ["Chelsea", "1"],
            ["Milan", "1"]]})
        # Two begun ones (Ukrainian club, then the leader), two planned ones.
        self.assertEqual(made["m"], [
            [NOW - 46 * 3600, "Shakhtar", "Chelsea", 0, 0], [NOW - 3600, "Chelsea", "Arsenal"],
            [NOW + 101 * 3600, "Arsenal", "1. FC Koln"],
            [NOW + 102 * 3600, "Real Madrid", "Shakhtar"]])

    def test_goals(self):
        cup = match(-5, "A", "B", (1, 1), 1, (2, 1))
        self.assertEqual(st.final_goals(cup), [2, 1])
        self.assertIsNone(st.final_goals(match(-1, "A", "B")))
        cup["matchResults"] = []   # over, but nobody wrote the result
        self.assertIsNone(st.final_goals(cup))
        self.assertIsNone(st.final_goals(match(-5, "A", "B", (100, 0))))

    def test_ukrainian_clubs(self):
        self.save("ucl", SEASON)
        for key in ("uel", "uecl"):
            self.save(key, [match(5, "A", "B")])
        made = st.ukrainian_file(NOW, self.pages)
        self.assertEqual(made["table"]["rows"], [])
        self.assertEqual([(item[0] - NOW) // 3600 for item in made["m"]], [-399, -46, 102, 900])
        self.assertTrue(all("Shakhtar" in item for item in made["m"]))

    def test_team_names(self):
        """Names seen at OpenLigaDB: German, missing, with other letters."""
        for full, short, shown in (
                ("Shakhtar Donetsk", "Shakhtar Donetsk", "Shakhtar"),
                ("Sporting Braga", "Braga", "Braga"), ("Sporting CP", "Sporting", "Sporting"),
                ("SSC Napoli ", "", "Napoli"), ("Panathinaikos FC", None, "Panathinaik."),
                ("Lillestr\u00f8m SK", "Lillestr\u00f8m", "Lillestrom"),
                ("1. FC K\u00f6ln", "K\u00f6ln", "Koln"), ("Trabzonspor", "", "Trabzonspor")):
            self.assertEqual(st.team_name({"teamName": full, "shortName": short}), shown)
        names = list(st.TEAM_NAMES.values())
        self.assertTrue(all(len(name) <= st.TEAM_CHARS and name.isascii() for name in names))

    def test_no_ukrainian_club(self):
        for key in st.CUPS:
            self.save(key, [match(5, "A", "B")])
        self.assertEqual(st.ukrainian_file(NOW, self.pages)["m"], [])

    def test_one_failure(self):
        """A broken competition leaves the others alone."""
        self.save("pl", SEASON)
        out = self.pages / "out"
        out.mkdir()
        (out / "football-bl1.json").write_text("old", encoding="utf-8")
        (self.pages / "football-bl1.json").write_text("[]", encoding="utf-8")
        code = st.main(["--out", str(out), "--pages", str(self.pages), "--now", str(NOW),
                        "--only", "bl1", "pl"])
        self.assertEqual(code, 1)
        self.assertEqual((out / "football-bl1.json").read_text(encoding="utf-8"), "old")
        self.assertTrue((out / "football-pl.json").exists())

    def run_all(self, broken):
        """A run for every file, with files from before; `broken` is the
        answer about the Champions League. Returns the exit code and the
        names of the files that stayed as they were."""
        f1_pages(self.pages)
        for key in st.LEAGUES:
            self.save(key, SEASON)
        self.save("ucl", broken)
        out = self.pages / "out"
        out.mkdir(exist_ok=True)
        files = [name for name, _ in st.makers().values()]
        for name in files:
            (out / name).write_text("old", encoding="utf-8")
        code = st.main(["--out", str(out), "--pages", str(self.pages), "--now", str(NOW)])
        return code, {name for name in files
                      if (out / name).read_text(encoding="utf-8") == "old"}

    def test_malformed_match(self):
        """Parts of a match that are not what they should be stop only the
        two files made from that competition, in the usual order of a run."""
        self.assertEqual(self.run_all(SEASON), (0, set()))
        good = match(-5, "A", "B", (1, 0))
        for part in ({"team1": None}, {"team2": 7}, {"team1": {"teamName": None}},
                     {"team1": {"teamName": "A", "shortName": ["A"]}}, {"matchResults": [None]},
                     {"matchResults": 7}, {"matchResults": {"a": 1}}, {"group": None},
                     {"matchDateTimeUTC": None}):
            with self.subTest(part=part):
                self.assertEqual(self.run_all([{**good, **part}]),
                                 (1, {"football-ua.json", "football-ucl.json"}))
        self.assertEqual(self.run_all([None]), (1, {"football-ua.json", "football-ucl.json"}))


class SampleTests(unittest.TestCase):
    """The files the panel's reader is tested with are what the script
    writes now."""

    def test_samples(self):
        with tempfile.TemporaryDirectory() as folder:
            for name, text in samples(folder).items():
                self.assertEqual((TESTS / "samples" / name).read_text(encoding="utf-8"), text)
                self.assertLess(len(text), 1024)


def samples(folder):
    """Make the sample files; returns their texts by name."""
    f1_pages(folder)
    (Path(folder) / "football-ucl.json").write_text(json.dumps(SEASON), encoding="utf-8")
    out = Path(folder) / "out"
    out.mkdir()
    st.main(["--out", str(out), "--pages", folder, "--now", str(NOW), "--only", "f1", "ucl"])
    return {path.name: path.read_text(encoding="utf-8") for path in out.iterdir()}


if __name__ == "__main__":
    if "--update" in sys.argv:
        with tempfile.TemporaryDirectory() as work:
            for sample_name, sample_text in samples(work).items():
                (TESTS / "samples" / sample_name).write_text(sample_text, encoding="utf-8")
    else:
        unittest.main()
