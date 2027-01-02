#!/usr/bin/env python3
"""Collect sports tables and football matches into small files for the panel.

The panel is too small to read the answers of the sports services itself.
This script asks two free services that need no key and writes one small
file for Formula 1 and one for each football competition:

    f1-tables.json       result of the last race and the first five of the
                         drivers' and the teams' standings (Jolpica F1)
    football-ucl.json    Champions League: four matches, first five teams
    football-uel.json    Europa League
    football-uecl.json   Conference League
    football-pl.json     Premier League of England
    football-bl1.json    Bundesliga
    football-ua.json     matches of the Ukrainian clubs in the three cups
                         above (all football: OpenLigaDB)

A GitHub Actions job (.github/workflows/sports-events.yml) runs it every
three hours and publishes the files; the panel downloads only the files of
the views its owner chose. The formats are described in docs/SPORTS.md and
in src/MiniSportsTables.h, which reads them.

Each file is made on its own. When a service cannot be read, or its answer
is not what the script knows, that file is not written (the one published
before stays), the other files are, and the script ends with exit code 1.

Which four matches: two of the last match days and two of the next ones.
Of the matches played at the same time, those of Ukrainian clubs come
first, then those of the teams that stand higher in the table.

Examples:
    python3 tools/sports_tables.py --out publish/
    python3 tools/sports_tables.py --out publish/ --only f1 ucl
    python3 tools/sports_tables.py --out publish/ --pages saved/
    python3 tools/sports_tables.py --help

Needs: Python 3.8+, loguru (pip install loguru).

Licences: the Formula 1 data is under CC BY-NC-SA 4.0 (Jolpica F1), the
football data under the Open Database License, ODbL (OpenLigaDB). Every
file names its source and licence in its own field "src".
"""

import argparse
import json
import sys
import time
import urllib.error
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

from fuel_prices import PageError, download, write_file
from sports_events import SOURCE as F1_SOURCE
from sports_events import SPAN_SEC, USER_AGENT, ScheduleError, short_name

F1_URL = "https://api.jolpi.ca/ergast/f1/{year}/{what}.json?limit=5"
FOOTBALL_URL = "https://api.openligadb.de/getmatchdata/{league}/{season}"
FOOTBALL_SOURCE = "OpenLigaDB (openligadb.de), ODbL 1.0"
# A whole football season is one or two megabytes; more is a mistake.
MAX_ANSWER_BYTES = 8 * 1024 * 1024
FORMAT_VERSION = 1
# Limits of the panel (src/MiniSportsTables.h).
ROWS = 5
MATCHES = 4
TITLE_CHARS = 24
NAME_CHARS = 16
VALUE_CHARS = 12
TEAM_CHARS = 12
MAX_GOALS = 99
HOUR_SEC = 3600
NOT_FOUND = 404
# Matches that start within this time of each other are one match day.
MATCH_DAY_SEC = 48 * HOUR_SEC

# Football competitions: key of the file, league name at OpenLigaDB ("{season}"
# is the year the season began), number of rounds that count for the table.
LEAGUES = {
    "ucl": ("ucl", 8),
    "uel": ("uel{season}", 8),
    "uecl": ("uecl{season}", 6),
    "pl": ("pl", 38),
    "bl1": ("bl1", 34),
}
CUPS = ("ucl", "uel", "uecl")   # where the Ukrainian clubs of "ua" may play

# Ukrainian clubs: a part of the name at OpenLigaDB (small letters, German
# or English spelling) and the name on the panel.
UKRAINIAN = {
    "donezk": "Shakhtar", "donetsk": "Shakhtar",
    "dynamo kiew": "Dynamo Kyiv", "dynamo kyiv": "Dynamo Kyiv",
    "schytomyr": "Polissya", "zhytomyr": "Polissya",
    "tscherkassy": "LNZ Cherkasy", "cherkasy": "LNZ Cherkasy",
    "krywbas": "Kryvbas", "kryvbas": "Kryvbas",
    "olexandrija": "Oleksandriya", "oleksandriya": "Oleksandriya",
}
# Other teams whose short name at OpenLigaDB is missing, German, too long or
# only letters. The first part found in the full name is taken. A team not
# listed here keeps the short name that OpenLigaDB gives.
OTHER_TEAMS = {
    "ac mailand": "Milan", "inter mailand": "Inter", "neapel": "Napoli", "napoli": "Napoli",
    "as rom": "Roma", "bergamo": "Atalanta", "como": "Como", "monaco": "Monaco",
    "barcelona": "Barcelona", "real madrid": "Real Madrid", "atletico": "Atletico",
    "atl\u00e9tico": "Atletico", "sociedad": "R. Sociedad", "villarreal": "Villarreal",
    "st. germain": "Paris SG", "braga": "Braga", "sporting cp": "Sporting",
    "manchester city": "Man City", "manchester united": "Man United",
    "aston villa": "Aston Villa", "chelsea": "Chelsea", "brighton": "Brighton",
    "crystal palace": "C. Palace", "nottingham": "Nottingham", "schalke": "Schalke",
    "hamburger": "Hamburg", "kopenhagen": "Copenhagen", "br\u00fcgge": "Brugge",
    "nordsjaelland": "Nordsjaell.", "anderlecht": "Anderlecht", "gent": "Gent",
    "slavia prag": "Slavia Praha", "sparta prag": "Sparta Praha", "pilsen": "Plzen",
    "roter stern": "Crvena Zv.", "zagreb": "Din. Zagreb", "lugano": "Lugano",
    "thun": "Thun", "kairat": "Kairat", "olympiakos": "Olympiacos",
    "panathinaikos": "Panathinaik.", "omonia": "Omonia", "escaldes": "Inter Esc.",
    "zska sofia": "CSKA Sofia", "poznan": "Lech Poznan", "bialystok": "Jagiellonia",
    "kauno": "Zalgiris", "beer scheva": "Beer Sheva", "paphos": "Pafos",
}
# Letters that have no plain letter inside them, unlike "\u00fc" or "\u00e9".
PLAIN_LETTERS = str.maketrans({"\u00f8": "o", "\u00d8": "O", "\u0142": "l", "\u0141": "L",
                               "\u00df": "ss", "\u00e6": "ae", "\u0111": "d", "\u0131": "i"})
TEAM_NAMES = {**UKRAINIAN, **OTHER_TEAMS}


def text_of(value, limit):
    """`value` as the panel can show it: plain Latin letters, at most
    `limit` characters. Raises ScheduleError when it is not a text or
    nothing is left."""
    known = value if isinstance(value, str) else ""
    text = short_name(known.translate(PLAIN_LETTERS))[:limit].rstrip()
    if not text:
        raise ScheduleError(f"no text to show in {value!r}")
    return text


def object_of(value, what):
    """`value` when it is an object of the answer, as `what` has to be.
    Raises ScheduleError for anything else: a missing part, a number."""
    if not isinstance(value, dict):
        raise ScheduleError(f"{what} is not an object: {value!r}")
    return value


# ---- Formula 1 -------------------------------------------------------------

def read_f1(year, what, pages):
    """The answer "MRData" of the F1 service about `what` in one season.

    With `pages` it is read from <pages>/f1-<year>-<what>.json ("/" of
    `what` written as "-") in place of the service. A question the service
    does not answer is named in the log, because the error itself does not
    say which one it was.
    """
    if pages:
        name = f"f1-{year}-{what.replace('/', '-')}.json"
        text = (Path(pages) / name).read_text(encoding="utf-8")
    else:
        try:
            text = download(F1_URL.format(year=year, what=what), MAX_ANSWER_BYTES, USER_AGENT)
        except OSError as error:
            logger.info("Formula 1, {} {}: {}", year, what, error)
            raise
    return json.loads(text)["MRData"]


def race_gap(result, winner):
    """The last column of a race result: the whole time of the winner, the
    time behind the winner, or how many laps behind."""
    if "Time" in result:
        return result["Time"]["time"]
    laps = int(winner["laps"]) - int(result["laps"])
    if laps > 0:
        return f"+{laps} lap" + ("s" if laps > 1 else "")
    return result["status"]


def race_table(year, pages):
    """The first drivers of the last race of season `year`; None when the
    service knows no race of it. It says so with the answer 404 or with an
    empty list."""
    try:
        races = read_f1(year, "last/results", pages)["RaceTable"]["Races"]
    except urllib.error.HTTPError as error:
        if error.code != NOT_FOUND:
            raise
        return None
    if not races:
        return None
    results = races[0]["Results"][:ROWS]
    rows = [[text_of(item["Driver"]["familyName"], NAME_CHARS),
             text_of(race_gap(item, results[0]), VALUE_CHARS)] for item in results]
    return {"n": text_of(races[0]["raceName"], TITLE_CHARS), "rows": rows}


def standings_lists(year, what, pages):
    """The standings `what` ("driverstandings" or "constructorstandings") of
    season `year` as the service gives them; empty before its first race."""
    return read_f1(year, what, pages)["StandingsTable"]["StandingsLists"]


def standings_table(year, what, pages):
    """The first places of the standings `what` of season `year`."""
    lists = standings_lists(year, what, pages)
    if not lists:
        raise ScheduleError(f"no {what} of {year}")
    rows = []
    table = object_of(lists[0], what)
    for item in (table.get("DriverStandings") or table["ConstructorStandings"])[:ROWS]:
        name = (item["Driver"]["familyName"] if "Driver" in item
                else str(item["Constructor"]["name"] or "").replace(" F1 Team", ""))
        rows.append([text_of(name, NAME_CHARS), text_of(item["points"], VALUE_CHARS)])
    return {"n": str(year), "rows": rows}


def f1_file(now, pages):
    """The content of f1-tables.json. Before the first race of a year it
    is about the year before.

    The year before is taken only when the new season has no standings
    either. A race that is missing in the middle of a season is an error:
    the file published before is newer than the last season.
    """
    year = datetime.fromtimestamp(now, timezone.utc).year
    race = race_table(year, pages)
    if race is None and standings_lists(year, "driverstandings", pages) == []:
        year -= 1
        race = race_table(year, pages)
    if race is None:
        raise ScheduleError(f"no race results in {year}")
    return {"v": FORMAT_VERSION, "t": now, "src": F1_SOURCE, "race": race,
            "drivers": standings_table(year, "driverstandings", pages),
            "teams": standings_table(year, "constructorstandings", pages)}


# ---- Football --------------------------------------------------------------

def team_name(team):
    """The name of a team on the panel (TEAM_NAMES, else its short name)."""
    team = object_of(team, "a team")
    full = str(team.get("teamName") or "").lower()
    for part, name in TEAM_NAMES.items():
        if part in full:
            return name
    return text_of(team.get("shortName") or team.get("teamName"), TEAM_CHARS)


def final_goals(match):
    """The goals of both teams once a match is over, else None. With extra
    time it is the score after it; a penalty shoot-out does not count."""
    if match.get("matchIsFinished") is not True:
        return None
    found = None
    for result in match.get("matchResults") or []:
        name = str(object_of(result, "a match result").get("resultName", ""))
        if name == "Endergebnis" and found is None or "Verl\u00e4ngerung" in name:
            found = [result["pointsTeam1"], result["pointsTeam2"]]
    if found and all(isinstance(g, int) and 0 <= g <= MAX_GOALS for g in found):
        return found
    return None


def read_match(item):
    """One match of OpenLigaDB as the script uses it."""
    start = datetime.strptime(item["matchDateTimeUTC"], "%Y-%m-%dT%H:%M:%SZ")
    return {"start": int(start.replace(tzinfo=timezone.utc).timestamp()),
            "round": int(item["group"]["groupOrderID"]),
            "teams": (team_name(item["team1"]), team_name(item["team2"])),
            "goals": final_goals(item)}


def read_league(key, now, pages):
    """All matches of the running season of one competition.

    A season begins in July. With `pages` the answer is read from
    <pages>/football-<key>.json in place of the service.
    """
    today = datetime.fromtimestamp(now, timezone.utc)
    season = today.year if today.month >= 7 else today.year - 1
    if pages:
        text = (Path(pages) / f"football-{key}.json").read_text(encoding="utf-8")
    else:
        league = LEAGUES[key][0].format(season=season)
        text = download(FOOTBALL_URL.format(league=league, season=season),
                        MAX_ANSWER_BYTES, USER_AGENT)
    answer = json.loads(text)
    if not isinstance(answer, list) or not answer:
        raise ScheduleError(f"{key}: no matches in season {season}")
    return season, [read_match(item) for item in answer]


def standing(matches, rounds):
    """Teams in the order of the table with their points, counted from the
    matches of the first `rounds` rounds: by points, then by the goal
    difference, then by the goals scored. A team without a finished match
    is in it with 0 points."""
    score = {}
    for match in matches:
        if match["round"] > rounds:
            continue
        for side, team in enumerate(match["teams"]):
            points, difference, scored = score.get(team, (0, 0, 0))
            if match["goals"]:
                own, other = match["goals"][side], match["goals"][1 - side]
                points += 3 if own > other else 1 if own == other else 0
                difference += own - other
                scored += own
            score[team] = (points, difference, scored)
    order = sorted(score, key=lambda team: [-part for part in score[team]] + [team])
    return [[team, str(score[team][0])] for team in order]


def match_day(matches, places, latest):
    """Two matches of the last (`latest`) or the first match day among
    `matches`: Ukrainian clubs first, then the teams higher in the table.
    Without `places` (the matches of the Ukrainian clubs alone) it is the
    last or the first two matches."""
    if not matches:
        return []
    starts = [match["start"] for match in matches]
    edge = max(starts) if latest else min(starts)
    if not places:
        return sorted(matches, key=lambda match: abs(match["start"] - edge))[:MATCHES // 2]

    def interest(match):
        ukrainian = any(team in UKRAINIAN.values() for team in match["teams"])
        return (not ukrainian, sum(places.get(team, 99) for team in match["teams"]),
                match["start"])

    day = [match for match in matches if abs(match["start"] - edge) < MATCH_DAY_SEC]
    return sorted(day, key=interest)[:MATCHES // 2]


def chosen_matches(matches, places, now):
    """The matches for the screen, in the order they start."""
    near = [match for match in matches if abs(match["start"] - now) < SPAN_SEC]
    begun = [match for match in near if match["start"] <= now]
    planned = [match for match in near if match["start"] > now]
    chosen = match_day(begun, places, True) + match_day(planned, places, False)
    chosen.sort(key=lambda match: match["start"])
    return [[match["start"], *match["teams"], *(match["goals"] or [])] for match in chosen]


def football_file(season, rows, matches, places, now):
    """The content of one football file."""
    return {"v": FORMAT_VERSION, "t": now, "src": FOOTBALL_SOURCE,
            "table": {"n": f"{season}/{(season + 1) % 100:02d}", "rows": rows[:ROWS]},
            "m": chosen_matches(matches, places, now)}


def league_file(key, now, pages):
    """The content of the file of one competition."""
    season, matches = read_league(key, now, pages)
    rows = standing(matches, LEAGUES[key][1])
    places = {team: place for place, (team, _) in enumerate(rows)}
    return football_file(season, rows, matches, places, now)


def ukrainian_file(now, pages):
    """The content of football-ua.json: the matches of Ukrainian clubs in
    the European cups, no table (the clubs play in different cups)."""
    found = []
    for key in CUPS:
        season, matches = read_league(key, now, pages)
        found += [match for match in matches
                  if any(team in UKRAINIAN.values() for team in match["teams"])]
    return football_file(season, [], found, {}, now)


# ---- The files ---------------------------------------------------------------

def makers():
    """What the script can make: a short name, the file and its function."""
    files = {"f1": ("f1-tables.json", f1_file), "ua": ("football-ua.json", ukrainian_file)}
    for key in LEAGUES:
        files[key] = (f"football-{key}.json",
                      lambda now, pages, league=key: league_file(league, now, pages))
    return files


def write_one(name, folder, now, pages):
    """Make and write one file; False when it could not be made."""
    file_name, make = makers()[name]
    try:
        content = make(now, pages)
    except (PageError, OSError, ValueError, KeyError, TypeError, IndexError) as error:
        logger.error("{} not made, the old one stays: {!r}", file_name, error)
        return False
    text = json.dumps(content, separators=(",", ":")) + "\n"
    write_file(Path(folder) / file_name, text)
    logger.success("{}: {} bytes", file_name, len(text))
    return True


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n", maxsplit=1)[0],
        epilog="See docs/SPORTS.md for the file formats. The exit code is 0 when "
               "every file was written, 1 when one was not.")
    parser.add_argument("--out", required=True, help="folder for the files; it must exist")
    parser.add_argument("--only", nargs="+", choices=sorted(makers()), metavar="NAME",
                        help="make only these files: " + ", ".join(sorted(makers())))
    parser.add_argument("--pages", help="folder with saved answers to read in place of "
                        "the services, for trying the script")
    parser.add_argument("--now", type=int, help="Unix time to use as now (for trying the "
                        "script; default: the clock of the computer)")
    return parser.parse_args(argv)


def main(argv=None):
    """Make the files; returns the exit code."""
    args = parse_args(argv)
    now = args.now if args.now is not None else int(time.time())
    done = [write_one(name, args.out, now, args.pages) for name in args.only or makers()]
    return 0 if all(done) else 1


if __name__ == "__main__":
    sys.exit(main())
