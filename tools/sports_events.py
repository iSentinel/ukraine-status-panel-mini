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
    {"v":1,"t":1800000000,"f1":[{"r":1,"n":"Australian GP",
     "s":[["fp1",1800100000],["fp2",1800114400],["fp3",1800186800],
          ["q",1800200400],["race",1800278400]]}]}

Session names: fp1, fp2, fp3 (practice), sq (sprint qualifying), spr
(sprint), q (qualifying), race. A weekend keeps only the sessions whose
start time is known, at most five, and the race is always the last one.

When a request fails, nothing is written and the script ends with exit
code 1: the old file stays published, and the panel shows it as old after
two days.

Examples:
    python3 tools/sports_events.py --out sports.json
    python3 tools/sports_events.py --out sports.json --pages saved/
    python3 tools/sports_events.py --help

Needs: Python 3.8+, loguru (pip install loguru). See docs/SPORTS.md.

The calendar data of Jolpica F1 is shared under the licence CC BY-NC-SA
4.0 (https://creativecommons.org/licenses/by-nc-sa/4.0/): the published
file is under the same licence and names its source in docs/SPORTS.md.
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
WEEKENDS = 2            # weekends written to the file
SESSIONS = 5            # sessions of one weekend the panel shows
NAME_CHARS = 24         # longest weekend name the panel shows
MAX_ROUND = 40          # the panel refuses a higher round number
# A weekend stays in the file for three hours after its race starts, as
# long as the panel shows it (src/MiniSports.h, kSportsAfterRaceSec).
AFTER_RACE_SEC = 3 * 3600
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


def unix_time(day, clock):
    """Unix seconds of a date "2027-03-14" and a UTC time "05:00:00Z".

    Returns None when the time is not known yet (the service leaves it
    out) or cannot be read.
    """
    if not day or not clock:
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
    the date and time of the race.
    """
    found = []
    for field, name in SESSION_FIELDS:
        part = race.get(field) or {}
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
    or at one time, more than SESSIONS sessions, no name or a round number
    outside 1..MAX_ROUND."""
    sessions = sessions_of(race)
    name = short_name(race.get("raceName"))
    kinds = [kind for kind, _ in sessions]
    starts = [start for _, start in sessions]
    round_text = str(race.get("round", ""))
    usable = (sessions and kinds[-1] == "race" and len(set(kinds)) == len(kinds)
              and len(set(starts)) == len(starts) and len(sessions) <= SESSIONS
              and name and round_text.isdigit() and 1 <= int(round_text) <= MAX_ROUND)
    if not usable:
        logger.warning("left out: {} (round {})", race.get("raceName"), race.get("round"))
        return None
    return {"r": int(race["round"]), "n": name, "s": sessions}


def upcoming(races, now):
    """The next WEEKENDS weekends whose race started less than three hours
    ago or has not started yet, nearest first."""
    weekends = [w for w in (weekend_of(race) for race in races) if w]
    weekends.sort(key=lambda w: w["s"][-1][1])
    left = [w for w in weekends if w["s"][-1][1] + AFTER_RACE_SEC > now]
    return left[:WEEKENDS]


def read_season(year, pages=None):
    """The list of races of one season, as the service gives it.

    With `pages`, the answer is read from the file <pages>/<year>.json in
    place of the service (for trying the script without the network).
    Raises PageError, OSError or ValueError when the answer cannot be had
    or is not a season list.
    """
    if pages:
        text = (Path(pages) / f"{year}.json").read_text(encoding="utf-8")
    else:
        text = download(SEASON_URL.format(year=year), MAX_ANSWER_BYTES, USER_AGENT)
    races = json.loads(text)["MRData"]["RaceTable"]["Races"]
    if not isinstance(races, list):
        raise ValueError("the race list is not a list")
    return races


def collect(now, pages=None):
    """The weekends of the file, or None when a season could not be read."""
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
    return upcoming(races, now)


def file_text(weekends, now):
    """The text of the file: compact JSON and a line end."""
    return json.dumps({"v": FORMAT_VERSION, "t": now, "f1": weekends},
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
