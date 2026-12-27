#!/usr/bin/env python3
"""Compare the targets (drones, missiles, bombs) of NEPTUN and mapa.ua.

  target_stats.py record            save both lists once a minute
  target_stats.py report --days 7   compare them for the last 7 days

For every regional centre the report checks how close the nearest target is
and whether there is an official alert there. A target shown next to a city
without an alert is probably old or wrong. The data is kept in the folder
given with --data (default: data-targets), one file per day.
"""
import argparse
import gzip
import json
import signal
import time
from datetime import datetime, timedelta, timezone
from math import asin, cos, radians, sin, sqrt
from pathlib import Path
from statistics import median

from loguru import logger

from alert_stats import download, load_places
from feeds import FEEDS, read_official

NEPTUN_URL = "https://neptun.in.ua/api/v1/threats"
MAPA_URL = "https://mapa.ua/api/v1/current"
PAUSE_S = 60
KEEP_DAYS = 90
NEAR_KM = 30     # this close to a city there should be an alert
FAR_KM = 100     # a city with an alert should have a target within this
FRESH_S = 600    # age limit of the third line of the report
CITIES = {       # name: latitude, longitude, area of the official alerts
    "Київ": (50.45, 30.52, "область: м. Київ"),
    "Вінниця": (49.23, 28.47, "район: Вінницький"),
    "Дніпро": (48.46, 35.05, "район: Дніпровський"),
    "Житомир": (50.25, 28.66, "район: Житомирський"),
    "Запоріжжя": (47.84, 35.14, "район: Запорізький"),
    "Івано-Франківськ": (48.92, 24.71, "район: Івано-Франківський"),
    "Краматорськ": (48.74, 37.58, "район: Краматорський"),
    "Кропивницький": (48.51, 32.26, "район: Кропивницький"),
    "Луцьк": (50.75, 25.33, "район: Луцький"),
    "Львів": (49.84, 24.03, "район: Львівський"),
    "Миколаїв": (46.97, 32.00, "район: Миколаївський"),
    "Одеса": (46.48, 30.73, "район: Одеський"),
    "Полтава": (49.59, 34.55, "район: Полтавський"),
    "Рівне": (50.62, 26.25, "район: Рівненський"),
    "Суми": (50.91, 34.80, "район: Сумський"),
    "Тернопіль": (49.55, 25.59, "район: Тернопільський"),
    "Ужгород": (48.62, 22.29, "район: Ужгородський"),
    "Харків": (49.99, 36.23, "район: Харківський"),
    "Херсон": (46.64, 32.61, "район: Херсонський"),
    "Хмельницький": (49.42, 26.99, "район: Хмельницький"),
    "Черкаси": (49.44, 32.06, "район: Черкаський"),
    "Чернівці": (48.29, 25.94, "район: Чернівецький"),
    "Чернігів": (51.49, 31.29, "район: Чернігівський"),
}


def read_neptun(text, now):
    """Return the live targets of NEPTUN: [kind, latitude, longitude, age]."""
    result = []
    for item in json.loads(text)["threats"]:
        # "areaOnly": the point is only the middle of a region.
        if item.get("status") in ("stale", "resolved") or item.get("areaOnly"):
            continue
        seen = datetime.fromisoformat(item["updatedAt"].replace("Z", "+00:00"))
        result.append([item["type"], round(item["lat"], 3), round(item["lon"], 3),
                       round(now - seen.timestamp())])
    return result


def read_mapa(text, now):
    """Return the live targets of mapa.ua, at the place its map shows them."""
    result = []
    for item in json.loads(text)["objects"]:
        lat = item.get("predicted_lat") or item["lat"]
        lon = item.get("predicted_lon") or item["lon"]
        if item["status"] == "active" and lat and lon:
            result.append([item["kind"], round(lat, 3), round(lon, 3),
                           round(now - item["last_seen"])])
    return result


def take_sample(places):
    """Read both target lists and the official alerts at one moment."""
    now = time.time()
    official = FEEDS["siren.pp.ua"].url
    return {
        "at": datetime.fromtimestamp(now, timezone.utc).isoformat(timespec="seconds"),
        "neptun": read_neptun(download(NEPTUN_URL), now),
        "mapa": read_mapa(download(MAPA_URL), now),
        "alerts": sorted(read_official(download(official), places)),
    }


def record(folder):
    """Save a sample every minute; a minute with any trouble is left out."""
    folder.mkdir(parents=True, exist_ok=True)
    logger.add(folder / "target-stats.log", rotation="5 MB", retention=3)
    places = load_places(folder)
    logger.info("Recording targets to {}", folder)
    while True:
        began = time.monotonic()
        pause = PAUSE_S
        try:
            sample = take_sample(places)
            line = json.dumps(sample, ensure_ascii=False, separators=(",", ":"))
            # A stop of the service waits until the line is written.
            signal.pthread_sigmask(signal.SIG_BLOCK, {signal.SIGTERM})
            with gzip.open(folder / f"targets-{sample['at'][:10]}.jsonl.gz", "at",
                           encoding="utf-8") as out:
                out.write(line + "\n")
            for old in sorted(folder.glob("targets-*.gz"))[:-KEEP_DAYS]:
                old.unlink()
        except (OSError, ValueError, KeyError, TypeError) as error:
            logger.warning("This minute is left out: {!r}", error)
            if getattr(error, "code", 0) in (403, 429):
                pause = 10 * PAUSE_S
        finally:
            signal.pthread_sigmask(signal.SIG_UNBLOCK, {signal.SIGTERM})
        time.sleep(max(1.0, pause - (time.monotonic() - began)))


def distance(lat1, lon1, lat2, lon2):
    """Return the distance between two points in kilometres."""
    lat1, lon1, lat2, lon2 = map(radians, (lat1, lon1, lat2, lon2))
    part = sin((lat2 - lat1) / 2) ** 2 + cos(lat1) * cos(lat2) * sin((lon2 - lon1) / 2) ** 2
    return 12742 * asin(sqrt(part))


def load(folder, days):
    """Yield the samples of the last `days` days."""
    first = datetime.now(timezone.utc) - timedelta(days=days)
    for path in sorted(folder.glob("targets-*.jsonl.gz")):
        if path.name[8:18] < first.strftime("%Y-%m-%d"):
            continue
        try:
            with gzip.open(path, "rt", encoding="utf-8") as lines:
                for line in lines:
                    sample = json.loads(line)
                    if datetime.fromisoformat(sample["at"]) >= first:
                        yield sample
        except (EOFError, OSError, ValueError) as error:
            # A power cut can leave half a line: use what comes before it.
            logger.warning("{} is damaged: {!r}", path.name, error)


class Score:
    """The numbers of one line of the report."""

    def __init__(self):
        """Start from zero."""
        self.counts, self.ages = [], []
        self.near = self.near_calm = 0      # target close by; of them without alert
        self.alerts = self.alerts_empty = 0  # city has an alert; of them no target

    def add(self, targets, alerts):
        """Count one sample."""
        self.counts.append(len(targets))
        self.ages += [target[3] for target in targets]
        for lat, lon, area in CITIES.values():
            nearest = min((distance(lat, lon, t[1], t[2]) for t in targets), default=9999)
            if nearest <= NEAR_KM:
                self.near += 1
                self.near_calm += area not in alerts
            if area in alerts:
                self.alerts += 1
                self.alerts_empty += nearest > FAR_KM

    def line(self, name):
        """Return the numbers as one line of the table."""
        def share(part, whole):
            return f"{100 * part / whole:.0f}% of {whole}" if whole else "-"
        count = f"{median(self.counts):.0f}" if self.counts else "-"
        age = f"{median(self.ages) / 60:.0f}" if self.ages else "-"
        return (f"{name:22}{count:>9}{age:>9}{share(self.near_calm, self.near):>20}"
                f"{share(self.alerts_empty, self.alerts):>20}")


def print_report(folder, days):
    """Print the comparison."""
    scores = {"NEPTUN": Score(), "mapa.ua": Score(), "mapa.ua, up to 10 min": Score()}
    samples = 0
    for sample in load(folder, days):
        samples += 1
        fresh = [t for t in sample["mapa"] if t[3] <= FRESH_S]
        lists = (sample["neptun"], sample["mapa"], fresh)
        for score, targets in zip(scores.values(), lists):
            score.add(targets, set(sample["alerts"]))
    print(f"Samples (one a minute): {samples}, days: {days:g}")
    print(f"targets: usual number; age: minutes since the last report, usual;\n"
          f"near, calm: a target within {NEAR_KM} km of a city without an alert;\n"
          f"alert, empty: a city has an alert, but no target within {FAR_KM} km")
    print(f"{'service':22}{'targets':>9}{'age':>9}{'near, calm':>20}{'alert, empty':>20}")
    for name, score in scores.items():
        print(score.line(name))


def main():
    """Read the command line and start the chosen command."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["record", "report"])
    parser.add_argument("--data", type=Path, default=Path("data-targets"),
                        help="folder of the data")
    parser.add_argument("--days", type=float, default=7, help="days in the report")
    args = parser.parse_args()
    if args.command == "record":
        record(args.data)
    else:
        print_report(args.data, args.days)


if __name__ == "__main__":
    main()
