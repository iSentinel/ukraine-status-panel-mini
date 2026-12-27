#!/usr/bin/env python3
"""Make the table of districts of siren.pp.ua (src/MiniSirenPlaces.h).

siren.pp.ua names every place by a number. The panel needs to know in which
region a district is, in which district a community is, and which number has
the district that the owner chose. The settings keep that district as its
NEPTUN key, for example "бучанський" (tests/alert_districts.json).

Run it again only when the districts of Ukraine change:

    python3 tools/make_siren_places.py                       # asks the service
    python3 tools/make_siren_places.py --regions regions.json
    python3 tools/make_siren_places.py --help

The list of places is the answer of https://siren.pp.ua/api/v3/regions.

Needs: Python 3.8+, loguru (pip install loguru).
"""

import argparse
import json
import sys
from pathlib import Path
from urllib.request import urlopen

from loguru import logger

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "src" / "MiniSirenPlaces.h"
KEYS = ROOT / "tests" / "alert_districts.json"
URL = "https://siren.pp.ua/api/v3/regions"

# New names of districts, and the key NEPTUN still has for them.
RENAMED = {
    "самарівський": "новомосковський",
    "звягельський": "новоград-волинський",
    "володимирський": "володимир-волинський",
    "шептицький": "червоноградський",
    "берестинський": "красноградський",
}
# Cities that the service lists next to the regions, not inside them:
# number of the city -> (region, key of its district).
CITIES = {
    564: (12, "запорізький"),
    926: (17, "миколаївський"),
    1293: (22, "харківський"),
}

TEMPLATE = """\
#pragma once
// The districts of siren.pp.ua. Made by tools/make_siren_places.py: do not
// edit by hand. MiniSirenAlerts.h reads this table.
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {{
/** One district. Its number is kFirstSirenDistrict + its place in the table. */
struct SirenDistrict {{
  uint16_t region;      // number of its region, as in MiniRegionalEvidence.h
  uint16_t community;   // number of its first community; the rest follow it
  uint16_t key;         // sirenKeyHash() of its NEPTUN key
}};
/** A city that the service lists next to the regions. */
struct SirenCity {{
  uint16_t id;          // number of the city
  uint16_t district;    // number of its district
}};
constexpr uint16_t kFirstSirenDistrict={first};
constexpr uint16_t kLastSirenCommunity={last};
constexpr SirenCity kSirenCities[] USP_FLASH={{
{cities}
}};
constexpr SirenDistrict kSirenDistricts[] USP_FLASH={{
{districts}
}};
}}  // namespace uspmini
"""


def key_hash(key):
    """Return the same 16-bit number as sirenKeyHash() in MiniSirenAlerts.h."""
    value = 2166136261
    for byte in key.encode("utf-8"):
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return (value >> 16) ^ (value & 0xFFFF)


def neptun_key(name):
    """Return the NEPTUN key of a district from its name in the service."""
    key = name.replace(" район", "").replace("’", "'").lower()
    return RENAMED.get(key, key)


def read_districts(states, known):
    """Return [(number, region, first community, key), ...] by number.

    known: {region: [keys]} of tests/alert_districts.json. A district with a
    key that is not there stops the script: the panel could not choose it.
    """
    districts = []
    for state in states:
        for item in state["regionChildIds"]:
            key = neptun_key(item["regionName"])
            if key not in known[state["regionId"]]:
                raise ValueError(f"no key for {item['regionName']}")
            places = [int(place["regionId"]) for place in item["regionChildIds"]]
            districts.append(
                (int(item["regionId"]), int(state["regionId"]), min(places), key))
    return sorted(districts)


def check(districts, states):
    """Stop when the table could not hold these places without a mistake."""
    first = districts[0][0]
    if [item[0] for item in districts] != list(range(first, first + len(districts))):
        raise ValueError("the numbers of the districts have gaps")
    if len({key_hash(item[3]) for item in districts}) != len(districts):
        raise ValueError("two districts have the same key hash")
    for state in states:
        for item in state["regionChildIds"]:
            for place in item["regionChildIds"]:
                number = int(place["regionId"])
                nearest = max(
                    (d for d in districts if d[2] <= number), key=lambda d: d[2])
                if nearest[0] != int(item["regionId"]):
                    raise ValueError(f"community {number} is out of order")


def make_header(states, known):
    """Return the text of src/MiniSirenPlaces.h."""
    districts = read_districts(states, known)
    check(districts, states)
    numbers = {(region, key): number for number, region, _, key in districts}
    last = max(int(place["regionId"]) for state in states
               for item in state["regionChildIds"] for place in item["regionChildIds"])
    return TEMPLATE.format(
        first=districts[0][0], last=last,
        cities="\n".join(f"  {{{city},{numbers[home]}}}," for city, home in CITIES.items()),
        districts="\n".join(
            f"  {{{region},{community},0x{key_hash(key):04x}}},   // {number} {key}"
            for number, region, community, key in districts))


def main():
    """Read the places and write the header; 0 when it is written."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--regions", type=Path,
                        help="file with the answer of the service (default: ask it)")
    parser.add_argument("--out", type=Path, default=HEADER, help="header to write")
    args = parser.parse_args()
    if args.regions:
        text = args.regions.read_text(encoding="utf-8")
    else:
        with urlopen(URL, timeout=20) as answer:
            text = answer.read().decode("utf-8")
    known = json.loads(KEYS.read_text(encoding="utf-8"))
    args.out.write_text(make_header(json.loads(text)["states"], known), encoding="utf-8")
    logger.info("written: {}", args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
