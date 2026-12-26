#!/usr/bin/env python3
"""Collect the average fuel prices of Ukraine into one small file.

The second source of the panel's "Fuel" screen, beside the prices of the
chains (tools/fuel_prices.py). The site AZS24 publishes open data: every
day the lowest, the average and the highest price of each fuel over all
filling stations of Ukraine, as a CSV file under the licence CC BY 4.0
(https://azs24.com.ua/vidkryti-dani/). This script reads that file once,
takes the average price of petrol A-95, diesel and gas for the newest day
and writes it as a short JSON file, fuel-average.json.

An average over all stations is not the price of any chain, so it never
goes into fuel.json: it is a file of its own, with one record "ua" (all
of Ukraine) in the same shape as a chain record. The panel shows it as a
row "Average" when the user chooses it.

The file looks like this. The outer "t" is the time of collection; the
"t" of the record "ua" is the start (00:00 UTC) of the day the averages
are about, the oldest day when the fuels come from different days. So the
panel counts the age of the numbers from the data itself, not from the
collection: the same old day read again and again grows old on the
screen as it should. Prices are whole kopecks, 8165 means 81.65 UAH per
litre; "src" says where the numbers come from, as the licence asks:
    {"n":{"ua":{"a95":8165,"dp":9110,"lpg":4290,"t":1797465600}},
    "src":"AZS24 (azs24.com.ua), CC BY 4.0","t":1797480000,"v":1}

Examples:
    python3 tools/fuel_average.py --out fuel-average.json
    python3 tools/fuel_average.py --out fuel-average.json --csv saved.csv
    python3 tools/fuel_average.py --help

Needs: Python 3.8+, loguru (pip install loguru). See docs/FUEL_PRICES.md.
"""

import argparse
import csv
import hashlib
import json
import io
import math
import sys
import time
from datetime import date, datetime, timezone
from pathlib import Path

from loguru import logger

from fuel_prices import (MAX_PRICE, MIN_PRICE, PageError, fetch,
                         file_text, kopecks, load_previous, merge_chains,
                         page_summary, robots_allow, write_file)

# The open data file of AZS24: one row per day and fuel, for all of Ukraine.
SOURCE_URL = "https://azs24.com.ua/vidkryti-dani/tsiny-ukraina.csv"
# Written into the file: the licence CC BY 4.0 asks to name the source.
SOURCE = "AZS24 (azs24.com.ua), CC BY 4.0"
# The records of the file. Only one for now: the average of all Ukraine.
# The panel knows the record by this name; do not rename it.
AREAS = ("ua",)
# Fuel codes of AZS24 and the names the panel uses for them. Other fuels
# (A-92, A-98, branded A-95+ and DP+, methane) are skipped.
FUEL_CODES = {"a95": "a95", "dp": "dp", "gaz": "lpg"}
# The columns the script needs; a file without one of them has changed
# its layout and is not read.
COLUMNS = ("date", "fuel", "avg_uah", "prices_count")
# A day with fewer station prices than this is not used yet. Right after
# midnight the new day has only a few prices, and their average says
# little; the day before is taken until the new one has enough.
MIN_PRICES = 100
# Data older than this many days (by the calendar in UTC) is not current:
# the site has stopped updating the file, so it is not used. A day later
# than today (UTC) is not used either: it cannot be complete yet, and the
# day before is still there.
MAX_DATA_DAYS = 2
# An average that cannot be read anew is kept until the same moment, the
# end of the last day on which it would still be read from the site. Its
# time is the start (00:00 UTC) of its own day, so that day is added.
AVERAGE_KEEP_HOURS = (MAX_DATA_DAYS + 1) * 24


def row_value(row):
    """(day, panel fuel name, average price, number of prices) of one row.

    Returns None for a row of a fuel the panel does not show, for a row
    that cannot be read (an empty or broken field) and for a price that
    cannot be real (not a number, or outside MIN_PRICE..MAX_PRICE). Such a
    row is skipped before the newest day is chosen, so a broken newer row
    never hides a good older one.
    """
    fuel = FUEL_CODES.get((row.get("fuel") or "").strip())
    if not fuel:
        return None
    try:
        day = date.fromisoformat((row.get("date") or "").strip())
        price = float(row["avg_uah"])
        count = int(row["prices_count"])
    except (KeyError, TypeError, ValueError):
        return None
    if not math.isfinite(price) or not MIN_PRICE <= price <= MAX_PRICE:
        return None
    return day, fuel, price, count


def new_diagnostics(text, today):
    """Fixed-size evidence; hash decoded UTF-8 text, never log raw rows."""
    return {
        "today_utc": today.isoformat(),
        "source_text_sha256": hashlib.sha256(text.encode("utf-8")).hexdigest(),
        "rows": 0, "other_fuel": 0, "invalid": 0,
        "fuels": {fuel: {"eligible": 0, "too_few": 0, "too_old": 0,
                         "future": 0, "newest_valid_day": None,
                         "newest_day_max_count": None}
                  for fuel in sorted(FUEL_CODES.values())},
    }


def note_row(stats, day, count, today):
    """Count each rejection reason independently and latest valid date."""
    age = (today - day).days
    low = count < MIN_PRICES
    old = age > MAX_DATA_DAYS
    future = age < 0
    stats["too_few"] += low
    stats["too_old"] += old
    stats["future"] += future
    stats["eligible"] += not (low or old or future)
    day_text = day.isoformat()
    if stats["newest_valid_day"] is None or day_text > stats["newest_valid_day"]:
        stats["newest_valid_day"] = day_text
        stats["newest_day_max_count"] = count
    elif day_text == stats["newest_valid_day"]:
        stats["newest_day_max_count"] = max(stats["newest_day_max_count"], count)


def latest_averages(text, today, diagnostics=None):
    """The newest usable average price of each fuel in the CSV `text`.

    A day counts for a fuel when it has at least MIN_PRICES prices, is not
    later than `today` and not more than MAX_DATA_DAYS older. Returns
    {fuel: (day, price in UAH)}. Raises PageError when the file has not
    the expected columns. Optional diagnostics must come from
    new_diagnostics(); they do not change the selection rules.
    """
    # AZS24 may prefix the first field with a UTF-8 byte order mark.
    # Strip it before CSV parsing so a quoted first field also works.
    if text.startswith("\ufeff"):
        text = text[1:]
    if text.lstrip().startswith("<"):
        raise PageError("expected AZS24 CSV, received markup")
    reader = csv.DictReader(io.StringIO(text))
    missing = [name for name in COLUMNS if name not in (reader.fieldnames or [])]
    if missing:
        raise PageError("the file has no column " + ", ".join(missing))
    newest = {}   # fuel: (day, price)
    for row in reader:
        if diagnostics is not None:
            diagnostics["rows"] += 1
            tracked = (row.get("fuel") or "").strip() in FUEL_CODES
            if not tracked:
                diagnostics["other_fuel"] += 1
        value = row_value(row)
        if not value:
            if diagnostics is not None and tracked:
                diagnostics["invalid"] += 1
            continue
        day, fuel, price, count = value
        if diagnostics is not None:
            note_row(diagnostics["fuels"][fuel], day, count, today)
        if count < MIN_PRICES or not 0 <= (today - day).days <= MAX_DATA_DAYS:
            continue
        if fuel not in newest or day > newest[fuel][0]:
            newest[fuel] = (day, price)
    return newest


def day_start(day):
    """The start of `day` (00:00 UTC) in Unix seconds."""
    return int(datetime(day.year, day.month, day.day, tzinfo=timezone.utc).timestamp())


def average_record(newest):
    """The record "ua" for the averages `newest` ({fuel: (day, price)}).

    Its time "t" is the start of the oldest day among the fuels, so the
    record is never younger than any of its prices. Returns None when no
    price is left.
    """
    prices = kopecks({fuel: price for fuel, (_, price) in newest.items()})
    if not prices:
        return None
    oldest = min(day for fuel, (day, _) in newest.items() if fuel in prices)
    return {"t": day_start(oldest), **prices}


def utc_today():
    """Today's date by the calendar in UTC."""
    return datetime.now(timezone.utc).date()


def read_source(saved):
    """The text of the CSV, from the file `saved` or from the site, and
    where it came from, in words for the log.

    Returns None when robots.txt of the site does not allow reading it.
    """
    if saved:
        return Path(saved).read_text(encoding="utf-8"), "saved copy"
    if not robots_allow(SOURCE_URL):
        logger.warning("robots.txt of the site does not allow reading, skipped")
        return None
    return fetch(SOURCE_URL)


def read_average(saved=None, today=None):
    """The record of the average prices of Ukraine (see average_record),
    or None when it cannot be read.

    `saved` is a saved copy of the CSV to read in place of the site. When
    the answer has no usable prices, the log says what came instead.
    """
    try:
        source = read_source(saved)
    except (OSError, ValueError) as error:   # network, HTTP error, too long
        logger.warning("average prices not read: {}", error)
        return None
    if source is None:
        return None
    text, facts = source
    day = today or utc_today()
    diagnostics = new_diagnostics(text, day)
    try:
        record = average_record(latest_averages(text, day, diagnostics))
    except (ValueError, csv.Error) as error:   # not the expected file
        logger.warning("average prices not read: {} ({}; {})", error, facts,
                       page_summary(text))
        return None
    logger.info("AZS24 evidence: {}", json.dumps(diagnostics, sort_keys=True))
    if not record:
        logger.warning("no current average prices in the file ({})", facts)
        return None
    logger.info("average of Ukraine: {}", record)
    return record


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/FUEL_PRICES.md. The exit code is 1 when no "
               "current average could be read (nothing is written).")
    parser.add_argument("--out", required=True,
                        help="file to write, for example fuel-average.json")
    parser.add_argument("--previous", help="the file written last time: when the "
                        "average cannot be read now, it is kept from there")
    parser.add_argument("--csv", help="saved copy of the CSV of AZS24 to read in "
                        "place of the site, for trying the reader")
    parser.add_argument("--keep-hours", type=int, default=AVERAGE_KEEP_HOURS,
                        help="how old a kept average may be, counted from the start "
                        f"of its day ({AVERAGE_KEEP_HOURS})")
    return parser.parse_args()


def main():
    """Read the average and write the file; returns the exit code."""
    args = parse_args()
    now = int(time.time())
    record = read_average(args.csv)
    fresh = {"ua": record} if record else {}
    areas = merge_chains(list(AREAS), fresh, load_previous(args.previous),
                         now, args.keep_hours * 3600)
    if not areas:
        logger.error("no average prices: nothing written")
        return 1
    text = file_text(areas, now, SOURCE)
    write_file(Path(args.out), text)
    logger.success("{}: {} bytes", args.out, len(text))
    return 0


if __name__ == "__main__":
    sys.exit(main())
