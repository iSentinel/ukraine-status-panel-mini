#!/usr/bin/env python3
"""Collect the next Formula 1 race weekends into one small file for the panel.

The panel is too small to read the whole season calendar itself. This
script asks the Jolpica F1 service (https://github.com/jolpica/jolpica-f1)
for the races of this year and of the next one, keeps the next two race
weekends that are not over yet, and writes them as a short JSON file. A
GitHub Actions job (.github/workflows/sports-events.yml) runs it every six
hours and publishes the file; the panel downloads that file.

The file looks like this ("t" is the time it was made, the session times
are Unix seconds in UTC; the panel shows them in its own time zone):
    {"v":1,"t":1800000000,"src":"Jolpica F1 (jolpi.ca), CC BY-NC-SA 4.0",
     "f1":[{"r":1,"n":"Australian GP",
     "s":[["fp1",1800100000],["fp2",1800114400],["fp3",1800186800],
          ["q",1800200400],["race",1800278400]]}]}

Session names: fp1, fp2, fp3 (practice), sq (sprint qualifying), spr
(sprint), q (qualifying), race. A weekend keeps only the sessions whose
start time is known, at most five, and the race is always the last one.

When a request fails, or the answer is not a season list the script
knows, or one of the next two races has no usable schedule (for example
its start time is not known yet), nothing is written and the script ends
with exit code 1: the old file stays published, the log names the race,
and the panel shows the old file as old after two days. A race is never
skipped silently, so the panel never shows a later race as the next one.
Before writing, the file is checked with the same rules as the panel's
reader (session times at most 400 days away, each weekend after the race
of the one before, and the rest): a file the panels would refuse is never
published over the last good one.

Examples:
    python3 tools/sports_events.py --out sports.json
    python3 tools/sports_events.py --out sports.json --pages saved/
    python3 tools/sports_events.py --help

Needs: Python 3.8+, loguru (pip install loguru). See docs/SPORTS.md.

The calendar data of Jolpica F1 is shared under the licence CC BY-NC-SA
4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/): the published
file is under the same licence and names its source and licence in its
own field "src" (and in docs/SPORTS.md).
"""

import argparse
import json
import sys
import time
import unicodedata
import urllib.error
from datetime import datetime, timezone
from pathlib import Path

from loguru import logger

from fuel_prices import PageError, download, write_file

# The service asks every program to give its own name and version.
USER_AGENT = "usp-mini-sports/1.0 (+https://github.com/iSentinel/ukraine-status-panel-mini)"
SEASON_URL = "https://api.jolpi.ca/ergast/f1/{year}/races.json?limit=100"
# A season list is about 30 KB; a bigger answer is a mistake.
MAX_ANSWER_BYTES = 1024 * 1024
FORMAT_VERSION = 1
# Source and licence of the data, written into every file (CC BY-NC-SA 4.0
# asks for both to travel with the data).
SOURCE = "Jolpica F1 (jolpi.ca), CC BY-NC-SA 4.0"
DAY_SEC = 86400
WEEKENDS = 2            # weekends written to the file
SESSIONS = 5            # sessions of one weekend the panel shows
NAME_CHARS = 24         # longest weekend name the panel shows
MAX_ROUND = 40          # the panel refuses a higher round number
# A weekend stays in the file for three hours after its race starts, as
# long as the panel shows it (src/MiniSports.h, kSportsAfterRaceSec).
AFTER_RACE_SEC = 3 * 3600
# The panel refuses a session more than 400 days from the time the file
# was made (src/MiniSports.h, kSportsSpanSec).
SPAN_SEC = 400 * DAY_SEC
# Session names the panel knows (src/MiniSports.h, kSportsSessionKeys).
KINDS = ("fp1", "fp2", "fp3", "sq", "spr", "q", "race")
# The sessions of a race in the season list, and their names in the file.
# 2023 called the sprint qualifying "SprintShootout".
SESSION_FIELDS = (
    ("FirstPractice", "fp1"),
    ("SecondPractice", "fp2"),
    ("ThirdPractice", "fp3"),
    ("SprintQualifying", "sq"),
    ("SprintShootout", "sq"),
    ("Sprint", "spr"),
    ("Qualifying", "q"),
)


class ScheduleError(ValueError):
    """The answer of the service cannot be trusted as a calendar."""


def unix_time(day, clock):
    """Unix seconds of a date "2027-03-14" and a UTC time "05:00:00Z".

    Returns None when the time is not known yet (the service leaves it
    out) or cannot be read.
    """
    if not isinstance(day, str) or not isinstance(clock, str):
        return None
    try:
        moment = datetime.strptime(f"{day} {clock.rstrip('Z')}", "%Y-%m-%d %H:%M:%S")
    except ValueError:
        return None
    return int(moment.replace(tzinfo=timezone.utc).timestamp())


def short_name(race_name):
    """The weekend name as the panel can show it.

    Letters with marks become plain ones ("São Paulo" -> "Sao Paulo"),
    since the screen fonts have only plain Latin letters; "Grand Prix"
    becomes "GP"; the name is cut to NAME_CHARS characters.
    """
    plain = unicodedata.normalize("NFKD", race_name or "")
    plain = plain.encode("ascii", "ignore").decode("ascii")
    plain = " ".join(plain.replace("Grand Prix", "GP").split())
    return plain[:NAME_CHARS].rstrip()


def sessions_of(race):
    """The sessions of one race with a known start, earliest first.

    Returns a list of [name, start] pairs. The race itself is added with
    the date and time of the race. Raises ScheduleError when a session is
    not an object.
    """
    found = []
    for field, name in SESSION_FIELDS:
        part = race.get(field, {})
        if not isinstance(part, dict):
            raise ScheduleError(f"race {race['round']}: {field} is not an object")
        start = unix_time(part.get("date"), part.get("time"))
        if start is not None:
            found.append([name, start])
    race_start = unix_time(race.get("date"), race.get("time"))
    if race_start is not None:
        found.append(["race", race_start])
    return sorted(found, key=lambda pair: pair[1])


def weekend_of(race):
    """One weekend as the file holds it, or None when the panel could not
    use it: no known race time, the race not last, two sessions of one kind
    or at one time, more than SESSIONS sessions or no name."""
    sessions = sessions_of(race)
    name = short_name(race["raceName"])
    kinds = [kind for kind, _ in sessions]
    starts = [start for _, start in sessions]
    usable = (sessions and kinds[-1] == "race" and len(set(kinds)) == len(kinds)
              and len(set(starts)) == len(starts) and len(sessions) <= SESSIONS
              and name)
    return {"r": int(race["round"]), "n": name, "s": sessions} if usable else None


def race_day(race):
    """Unix seconds of the start (00:00 UTC) of the race day."""
    return unix_time(race["date"], "00:00:00Z")


def upcoming(races, now):
    """The next WEEKENDS weekends whose race started less than three hours
    ago or has not started yet, nearest first.

    The races are taken in the order of their days. Raises ScheduleError
    when one of them, before WEEKENDS usable ones are found, has no usable
    schedule: skipping it would show a later race as the next one.
    """
    found = []
    for race in sorted(races, key=race_day):
        if race_day(race) + DAY_SEC + AFTER_RACE_SEC <= now:
            continue   # over by its day alone, whatever its time was
        weekend = weekend_of(race)
        if weekend is None:
            raise ScheduleError(f"{race['raceName']} ({race['season']}, round "
                                f"{race['round']}) has no usable schedule")
        if weekend["s"][-1][1] + AFTER_RACE_SEC > now:
            found.append(weekend)
        if len(found) == WEEKENDS:
            break
    return found


def check_race(race, year):
    """Raise ScheduleError when `race` is not a race of season `year` as
    the script knows it: an object with the season, a round 1..MAX_ROUND,
    a name and a day written as text."""
    if not isinstance(race, dict):
        raise ScheduleError("a race is not an object")
    fields = [race.get(key) for key in ("season", "round", "raceName", "date")]
    if not all(isinstance(value, str) for value in fields):
        raise ScheduleError(f"race {race.get('round')!r}: a field is missing or not text")
    if race["season"] != str(year) or race_day(race) is None:
        raise ScheduleError(f"race {race['round']}: wrong season or day")
    if not race["round"].isdigit() or not 1 <= int(race["round"]) <= MAX_ROUND:
        raise ScheduleError(f"race {race['round']!r}: round outside 1..{MAX_ROUND}")


def read_season(year, pages=None):
    """The list of races of one season, as the service gives it.

    With `pages`, the answer is read from the file <pages>/<year>.json in
    place of the service (for trying the script without the network).
    Raises PageError, OSError or ValueError (ScheduleError too) when the
    answer cannot be had, is cut (fewer races than its "total") or is not
    a season list: every race is checked with check_race(), and no round
    may come twice. An empty list is good: the season is not planned yet.
    """
    if pages:
        text = (Path(pages) / f"{year}.json").read_text(encoding="utf-8")
    else:
        text = download(SEASON_URL.format(year=year), MAX_ANSWER_BYTES, USER_AGENT)
    data = json.loads(text)["MRData"]
    races = data["RaceTable"]["Races"]
    if not isinstance(races, list) or str(data.get("total")) != str(len(races)):
        raise ScheduleError("the race list is not a whole list")
    for race in races:
        check_race(race, year)
    # As numbers, so "1" and "01" are the same round.
    rounds = [int(race["round"]) for race in races]
    if len(set(rounds)) != len(rounds):
        raise ScheduleError("a round comes twice")
    return races


def check_weekend(weekend, now):
    """Raise ScheduleError when the panel would refuse this weekend: the
    same checks as parseSportsWeekend() in src/MiniSports.h."""
    name, kinds = weekend["n"], [kind for kind, _ in weekend["s"]]
    starts = [start for _, start in weekend["s"]]
    problems = [
        (not name or len(name) > NAME_CHARS
         or not all(" " <= ch <= "~" for ch in name), "name"),
        (not 1 <= weekend["r"] <= MAX_ROUND, "round"),
        (not 1 <= len(starts) <= SESSIONS, "number of sessions"),
        (any(kind not in KINDS for kind in kinds), "session name"),
        (len(set(kinds)) != len(kinds) or kinds[-1:] != ["race"], "race not last"),
        (any(not 0 < start < 2 ** 32 or abs(start - now) >= SPAN_SEC
             for start in starts), "time more than 400 days away"),
        (any(a >= b for a, b in zip(starts, starts[1:])), "sessions not in order"),
    ]
    for failed, what in problems:
        if failed:
            raise ScheduleError(f"{weekend['n']!r} (round {weekend['r']}): {what}")


def check_file(weekends, now):
    """Raise ScheduleError when the panel would refuse the file made of
    these weekends at `now` (parseSports() in src/MiniSports.h): then
    nothing is written and the last good file stays published. Each
    weekend must start after the race of the one before it."""
    if len(weekends) > WEEKENDS:
        raise ScheduleError("too many weekends")
    for weekend in weekends:
        check_weekend(weekend, now)
    for before, after in zip(weekends, weekends[1:]):
        if after["s"][0][1] <= before["s"][-1][1]:
            raise ScheduleError(f"{after['n']!r} starts before the race of {before['n']!r}")


def collect(now, pages=None):
    """The weekends of the file, or None when a season could not be read
    or the next races have no usable schedule."""
    year = datetime.fromtimestamp(now, timezone.utc).year
    races = []
    for season in (year, year + 1):
        try:
            found = read_season(season, pages)
        except (PageError, OSError, ValueError, KeyError, TypeError,
                urllib.error.URLError) as error:
            logger.error("season {} not read: {}", season, error)
            return None
        logger.info("season {}: {} races", season, len(found))
        races += found
    try:
        weekends = upcoming(races, now)
        check_file(weekends, now)
        return weekends
    except ScheduleError as error:
        logger.error("{}", error)
        return None


def file_text(weekends, now):
    """The text of the file: compact JSON and a line end."""
    return json.dumps({"v": FORMAT_VERSION, "t": now, "src": SOURCE, "f1": weekends},
                      separators=(",", ":")) + "\n"


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/SPORTS.md for the file format. The exit code is 0 "
               "after writing the file, 1 when a season could not be read "
               "(nothing is written).")
    parser.add_argument("--out", required=True, help="file to write, for example sports.json")
    parser.add_argument("--pages", help="folder with saved answers (<year>.json) to read "
                        "in place of the service, for trying the script")
    parser.add_argument("--now", type=int,
                        help="Unix time to use as now (for trying the script; "
                             "default: the clock of the computer)")
    return parser.parse_args(argv)


def main(argv=None):
    """Collect the weekends and write the file; returns the exit code."""
    args = parse_args(argv)
    now = args.now if args.now is not None else int(time.time())
    weekends = collect(now, args.pages)
    if weekends is None:
        logger.error("nothing written: the old file stays")
        return 1
    text = file_text(weekends, now)
    write_file(Path(args.out), text)
    names = ", ".join(w["n"] for w in weekends) or "none planned"
    logger.success("{}: {} ({} bytes)", args.out, names, len(text))
    return 0


if __name__ == "__main__":
    sys.exit(main())
