#!/usr/bin/env python3
"""Collect the monobank exchange rates into one small file.

monobank gives its rates only as one list of all currency pairs, about
8.5 KB, sent in one piece. The SmallTV Ultra and the other ESP8266
panels have no memory to receive a piece of that size next to the alert
checks (docs/MONOBANK_RATES_FILE.md). This script reads the list once
and writes only what the panel shows: the pairs of the US dollar, the
euro and the Polish zloty to the hryvnia, with the time of collection.
The file is about 350 bytes, so the panel reads it like any small
answer.

The file is one JSON list on one line. Its first item says where the
numbers come from ("src"), when they were collected ("t", Unix seconds)
and the version of the layout ("v"). The other items are the bank's own
items, unchanged in meaning: buy and sell rates for the dollar and the
euro, a cross rate for the zloty. So the panel reads the file with the
same code as the bank's answer:
    [{"src":"monobank","t":1797480000,"v":1},
     {"currencyCodeA":840,"currencyCodeB":980,"date":1797470000,
      "rateBuy":45.06,"rateSell":45.4442},
     {"currencyCodeA":978,"currencyCodeB":980,"date":1797470000,
      "rateBuy":48.2,"rateSell":48.8},
     {"currencyCodeA":985,"currencyCodeB":980,"date":1797470000,
      "rateCross":11.25}]

Nothing is written unless all three pairs are in the answer with rates
that can be real: the old file then stays, and the panel shows its
rates as old.

Examples:
    python3 tools/mono_rates.py --out monobank.json
    python3 tools/mono_rates.py --out monobank.json --json saved.json
    python3 tools/mono_rates.py --help

Needs: Python 3.8+, loguru (pip install loguru).
See docs/MONOBANK_RATES_FILE.md.
"""

import argparse
import json
import math
import sys
import time
from pathlib import Path

from loguru import logger

from fuel_prices import PageError, fetch, write_file

# The public list of monobank; no account and no token are needed.
SOURCE_URL = "https://api.monobank.ua/bank/currency"
# Written into the file, and shown by the panel as the name of the source.
SOURCE = "monobank"
# The name this script gives to the bank's server.
USER_AGENT = "usp-mini-rates-collector/1.0"
FORMAT_VERSION = 1
# ISO 4217 numbers: the currencies the panel shows, and the hryvnia.
WANTED = (840, 978, 985)   # USD, EUR, PLN
HRYVNIA = 980
# A rate outside this range (hryvnias for one unit) cannot be real. The
# panel has the same upper limit (kRateMax in src/MiniCurrency.h).
MIN_RATE = 0.0001
MAX_RATE = 10000.0
# The bank's answer is about 8.5 KB; a much longer one is not read.
MAX_ANSWER_BYTES = 64 * 1024
# Limits of the panel: one item of the list (kCurrencyItemMax in
# src/MiniCurrency.h) and the whole file, which must fit into one small
# network packet of the panel with room to spare.
MAX_ITEM_BYTES = 200
MAX_FILE_BYTES = 512


def rate(value):
    """`value` as a rate, or None when it is not a number that can be real.

    True and False are not numbers here, although Python counts them as
    1 and 0.
    """
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return None
    if not math.isfinite(value) or not MIN_RATE <= value <= MAX_RATE:
        return None
    return value


def pair_item(entry):
    """The item of the file for one entry of the bank's list.

    Buy and sell rates are taken when both are real, otherwise the cross
    rate. Returns None when the entry has no usable rate.
    """
    item = {"currencyCodeA": entry["currencyCodeA"], "currencyCodeB": HRYVNIA}
    if isinstance(entry.get("date"), int) and not isinstance(entry["date"], bool):
        item["date"] = entry["date"]
    buy, sell = rate(entry.get("rateBuy")), rate(entry.get("rateSell"))
    cross = rate(entry.get("rateCross"))
    if buy is not None and sell is not None:
        item.update(rateBuy=buy, rateSell=sell)
    elif cross is not None:
        item["rateCross"] = cross
    else:
        return None
    return item


def wanted_pairs(text):
    """The items of the three wanted pairs in the bank's answer `text`,
    in the order of WANTED.

    Raises PageError when the answer is not the expected list, when a
    wanted pair is missing, comes twice or has no usable rate.
    """
    try:
        entries = json.loads(text)
    except ValueError as error:
        raise PageError(f"the answer is not JSON: {error}") from error
    if not isinstance(entries, list):
        raise PageError("the answer is not a list")
    found = {}
    for entry in entries:
        if not isinstance(entry, dict) or entry.get("currencyCodeB") != HRYVNIA:
            continue
        code = entry.get("currencyCodeA")
        if isinstance(code, bool) or code not in WANTED:
            continue
        if code in found:
            raise PageError(f"the pair {code} comes twice")
        found[code] = pair_item(entry)
    missing = [str(code) for code in WANTED if not found.get(code)]
    if missing:
        raise PageError("no usable rate for " + ", ".join(missing))
    return [found[code] for code in WANTED]


def file_text(pairs, now):
    """The text of the file: the item about the file, then `pairs`.

    Raises PageError when the file or one of its items would be too long
    for the panel.
    """
    items = [{"src": SOURCE, "t": int(now), "v": FORMAT_VERSION}, *pairs]
    parts = [json.dumps(item, sort_keys=True, separators=(",", ":"))
             for item in items]
    longest = max(len(part.encode("utf-8")) for part in parts)
    if longest > MAX_ITEM_BYTES:
        raise PageError(f"an item of {longest} bytes is too long for the panel")
    text = "[" + ",".join(parts) + "]\n"
    if len(text.encode("utf-8")) > MAX_FILE_BYTES:
        raise PageError(f"the file would be longer than {MAX_FILE_BYTES} bytes")
    return text


def file_time(text):
    """The time of collection ("t") written in the file `text`, 0 when
    the text is not a file of this layout."""
    try:
        first = json.loads(text)[0]
        made = first["t"]
    except (ValueError, LookupError, TypeError):
        return 0
    if isinstance(made, bool) or not isinstance(made, int) or made < 0:
        return 0
    return made


def read_rates(saved=None, now=None):
    """The text of the file made from the bank's answer, or None when
    the rates cannot be read (the reason goes to the log).

    `saved` is a saved copy of the answer to read in place of the bank.
    """
    try:
        if saved:
            text, facts = Path(saved).read_text(encoding="utf-8"), "saved copy"
        else:
            text, facts = fetch(SOURCE_URL, MAX_ANSWER_BYTES, USER_AGENT)
        logger.info("answer: {}", facts)
        return file_text(wanted_pairs(text), now or time.time())
    except (OSError, ValueError) as error:   # network, HTTP error, bad answer
        logger.warning("monobank rates not read: {}", error)
        return None


def parse_args(argv=None):
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/MONOBANK_RATES_FILE.md. The exit code is 1 when "
               "the rates could not be read (nothing is written).")
    parser.add_argument("--out", required=True,
                        help="file to write, for example monobank.json")
    parser.add_argument("--json", help="saved copy of the bank's answer to "
                        "read in place of the bank, for trying the reader")
    return parser.parse_args(argv)


def main(argv=None):
    """Read the rates and write the file; returns the exit code."""
    args = parse_args(argv)
    text = read_rates(args.json)
    if text is None:
        logger.error("no rates: nothing written")
        return 1
    write_file(Path(args.out), text)
    logger.success("{}: {} bytes", args.out, len(text.encode("utf-8")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
