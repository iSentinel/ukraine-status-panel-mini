#!/usr/bin/env python3
"""Collect fuel prices of Ukrainian filling station chains into one small file.

The panel is too small to read the web sites of the chains itself. This
script reads the public price page of every chain once, takes the prices
of petrol A-95, diesel and gas, and writes them as a short JSON file. A
GitHub Actions job (.github/workflows/fuel-prices.yml) runs it every few
hours and publishes the file; the panel downloads that file.

A chain is read only if its robots.txt allows it. A chain that cannot be
read keeps its last prices from the previous file for a day, then it is
left out. Prices are whole kopecks: 5899 means 58.99 UAH per litre.

The file looks like this ("t" is the time of collection, Unix seconds):
    {"v":1,"t":1797260000,"n":{"wog":{"t":1797260000,"a95":5899,"dp":5549,
    "lpg":3299}}}

Examples:
    python3 tools/fuel_prices.py --out fuel.json
    python3 tools/fuel_prices.py --out fuel.json --previous old.json
    python3 tools/fuel_prices.py --out fuel.json --only wog,okko
    python3 tools/fuel_prices.py --out fuel.json --pages saved_pages/
    python3 tools/fuel_prices.py --help

Needs: Python 3.8+, loguru (pip install loguru). See docs/FUEL_PRICES.md.

The page readers follow the ones of the project ukraine-fuel-prices
(https://github.com/serg-ill/ukraine-fuel-prices, MIT licence, its text is
in tools/LICENSE-UKRAINE-FUEL-PRICES).
"""

import argparse
import http.client
import json
import re
import sys
import time
import urllib.error
import urllib.request
import urllib.robotparser
from html import unescape
from pathlib import Path
from urllib.parse import urlsplit

from loguru import logger

# Name the script gives to the sites. It says what it is and nothing more.
USER_AGENT = "fuel-price-collector/1.0"
TIMEOUT_SEC = 20
# The most the script reads from a site. A price page is far smaller
# (about 0.3 MB at most); a bigger answer is a mistake and is not read.
MAX_PAGE_BYTES = 2 * 1024 * 1024
MAX_ROBOTS_BYTES = 512 * 1024
# Answers to robots.txt that mean "there is no such file": no rules, so
# reading is allowed. Any other error (no access, too many requests, the
# site is down) means the page is not read this time.
ROBOTS_MISSING = (404, 410)
SUMMARY_CHARS = 200   # visible text of a page (or of an error) shown in the log
# The summary of a page looks at this many characters from its start. The
# time it takes grows with the square of the length on a page of "<" only:
# about a second for these, half an hour for a page of MAX_PAGE_BYTES.
SUMMARY_SCAN_CHARS = 50_000
HEADER_CHARS = 80     # part of an HTTP header shown in the log
FORMAT_VERSION = 1
KEEP_HOURS = 24       # how long a chain keeps prices that cannot be read anew
# The fuels the panel shows, as they are named in the file.
FUELS = ("a95", "dp", "lpg")
# A price outside these limits (UAH per litre) is a reading mistake.
MIN_PRICE = 5.0
MAX_PRICE = 200.0
NUMBER = r"([0-9]+[.,][0-9]+)"


class PageError(ValueError):
    """The page of a chain has no prices the script can read."""


def page_text(html):
    """The visible text of a page: tags removed, spaces joined."""
    text = unescape(re.sub(r"<[^>]+>", " ", html))
    return re.sub(r"\s+", " ", text).strip()


def page_summary(body):
    """A short description of a page for the log.

    Says how long the page is, its title and its first visible words, so
    the log shows what a site answered when no price was found in it (for
    example a page that asks the visitor to prove they are not a program).
    Only the first SUMMARY_SCAN_CHARS are looked at.
    """
    start = body[:SUMMARY_SCAN_CHARS]
    title = re.search(r"<title[^>]*>(.*?)</title>", start, re.IGNORECASE | re.DOTALL)
    visible = re.sub(r"<(script|style)\b.*?</\1>", " ", start,
                     flags=re.IGNORECASE | re.DOTALL)
    return "{} characters, title {!r}, starts with {!r}".format(
        len(body), page_text(title.group(1)) if title else "",
        page_text(visible)[:SUMMARY_CHARS])


def to_price(value):
    """A price written as "58,99" or "58.99", as a number."""
    return float(value.replace(",", ".").replace(" ", ""))


def fuel_key(title):
    """Which of the panel's fuels a product name means, or None.

    Branded (more expensive) petrol and diesel, A-92, A-98, A-100, methane
    and AdBlue are not shown by the panel and give None.
    """
    name = re.sub(r"\s+", " ", title).strip().lower()
    branded = ("pro", "ventus", "evox", "+", "mustang",
               "nano", "pulls", "еко", "eco")
    if any(word in name for word in ("adblue", "ad blue", "метан", "100", "98", "92")):
        return None
    if "газ" in name or "lpg" in name:
        return "lpg"
    if any(word in name for word in branded):
        return None
    if "95" in name:
        return "a95"
    if any(word in name for word in ("diesel", "дп", "дизел")):
        return "dp"
    return None


def first_matches(text, patterns):
    """Prices found by `patterns`: {fuel: regular expression with one group}."""
    prices = {}
    for fuel, pattern in patterns.items():
        match = re.search(pattern, text, re.IGNORECASE)
        if match:
            prices[fuel] = to_price(match.group(1))
    return prices


def titled_prices(pairs):
    """Prices from (product name, price text) pairs; the first of a fuel wins."""
    prices = {}
    for title, value in pairs:
        fuel = fuel_key(title)
        if fuel and fuel not in prices:
            prices[fuel] = to_price(value)
    return prices


def parse_autotrans(body):
    """Autotrans: the price block of the home page."""
    return first_matches(page_text(body), {
        "a95": r"EURO\s*95\s*" + NUMBER,
        "dp": r"EURO\s*ДП\s*" + NUMBER,
        "lpg": r"ГАЗ\s*пропан\s*бутан\s*" + NUMBER,
    })


def parse_wog(body):
    """WOG: the block of average prices of the chain."""
    return first_matches(page_text(body), {
        "a95": r"95\s+Євро5-Е10\s+" + NUMBER,
        "dp": r"ДП\s+Євро5\s+" + NUMBER,
        "lpg": r"ГАЗ\s+" + NUMBER,
    })


def parse_okko(body):
    """OKKO: the fuel records inside the data of the page."""
    codes = {"A-95": "a95", "DP": "dp", "SPBT": "lpg"}
    record = re.compile(
        r"\{[^{}]{0,260}?price:\s*[\"']" + NUMBER + r"[\"']"
        r"[^{}]{0,260}?fuel_code:\s*[\"']?([^,\"'}]+)", re.IGNORECASE)
    prices = {}
    for price, code in record.findall(body):
        fuel = codes.get(code.strip().upper())
        if fuel:
            prices[fuel] = to_price(price)
    return prices


def parse_klo(body):
    """KLO: pairs of a product name and its price.

    KLO sells two plain petrols: "Euro 95" and a cheaper "А-95". The first
    one is taken, as it is the fuel the other chains call A-95.
    """
    return titled_prices(re.findall(
        r"general-price-item__title[^>]*>\s*([^<]+?)\s*</div>"
        r".{0,500}?general-price-item__value[^>]*>\s*" + NUMBER,
        body, re.IGNORECASE | re.DOTALL))


def parse_bvs(body):
    """BVS: pairs of a product name and its price."""
    return titled_prices(re.findall(
        r"front-fuel-wgt-new__name[^>]*>\s*([^<]+?)\s*</span>"
        r".{0,500}?front-fuel-wgt-new__price[^>]*>\s*" + NUMBER,
        body, re.IGNORECASE | re.DOTALL))


def parse_marshal(body):
    """Marshal: the product list of the site's own data service (JSON)."""
    data = json.loads(body)
    page = data[0] if isinstance(data, list) and data else data
    if not isinstance(page, dict):
        raise PageError("the product list of Marshal was not found")
    items = page.get("msr_products_items_items", [])
    # A broken answer may hold null, a number or a text here in place of
    # the list. It is refused as a bad page, so only Marshal is skipped
    # this time and the other chains are still read.
    if not isinstance(items, list):
        raise PageError("the product list of Marshal is not a list")
    pairs = []
    for item in items:
        if not isinstance(item, dict):
            continue
        price = re.search(NUMBER, str(item.get("msr_products_items_price", "")))
        if price:
            pairs.append((str(item.get("msr_products_items_title", "")), price.group(1)))
    return titled_prices(pairs)


# The chains: short name in the file, address of the price page, its reader.
# The panel knows the chains by these short names; do not rename them.
# A chain is listed here only when its robots.txt and its published rules
# do not forbid reading the price page by a program (docs/FUEL_PRICES.md
# says which chains were left out and why).
CHAINS = {
    "wog": ("https://wog.ua/ua/fuels/", parse_wog),
    "okko": ("https://www.okko.ua/fuels", parse_okko),
    "klo": ("https://www.klo.ua/", parse_klo),
    "bvs": ("https://bvsua.com/", parse_bvs),
    "marshal": ("https://marshal.ua/wp-json/wp/v2/pages?slug=products", parse_marshal),
    "autotrans": ("https://autotrans.ua/", parse_autotrans),
}


def answer_facts(answer, size):
    """What the log says about an answer of a site besides its text: the
    HTTP status, the type, and the bytes received and announced."""
    kind = answer.headers.get("Content-Type", "none")[:HEADER_CHARS]
    announced = answer.headers.get("Content-Length", "not given")[:HEADER_CHARS]
    return (f"HTTP status {answer.status}, type {kind!r}, {size} bytes received, "
            f"length announced: {announced!r}")


def body_text(answer, body, facts):
    """The bytes `body` of an answer as text.

    Raises PageError when fewer bytes came than the site announced (the
    rest is lost, so the text cannot be trusted), and when the site names
    an encoding that Python does not know. `facts` go into the message.
    """
    announced = answer.headers.get("Content-Length", "")
    # An answer sent in chunks has its own end mark; its length is not used.
    chunked = answer.headers.get("Transfer-Encoding") is not None
    if announced.isdigit() and not chunked and len(body) < int(announced):
        raise PageError(f"the answer was cut short ({facts})")
    charset = answer.headers.get_content_charset() or "utf-8"
    try:
        return body.decode(charset, "replace")
    except LookupError:
        raise PageError(f"unknown text encoding ({facts})") from None


def fetch(url, limit=MAX_PAGE_BYTES, user_agent=USER_AGENT):
    """The body of `url` as text, and the facts of the answer for the log
    (see answer_facts).

    `user_agent` is the name the script gives to the site (the sports
    collector, tools/sports_events.py, gives its own).

    Raises PageError when the answer is longer than `limit` bytes: such a
    page is not cut and read in part, it is not read at all. An answer
    that breaks off, is not valid HTTP or has an unknown text encoding is
    a PageError too.
    """
    request = urllib.request.Request(url, headers={"User-Agent": user_agent})
    try:
        with urllib.request.urlopen(request, timeout=TIMEOUT_SEC) as answer:
            declared = answer.headers.get("Content-Length", "")
            if declared.isdigit() and int(declared) > limit:
                raise PageError(f"the answer is {declared} bytes, more than {limit}")
            body = answer.read(limit + 1)   # one byte more shows a longer answer
            if len(body) > limit:
                raise PageError(f"the answer is longer than {limit} bytes")
            facts = answer_facts(answer, len(body))
            return body_text(answer, body, facts), facts
    except http.client.HTTPException as error:
        raise PageError(f"broken answer: {repr(error)[:SUMMARY_CHARS]}") from error


def download(url, limit=MAX_PAGE_BYTES, user_agent=USER_AGENT):
    """Only the body of `url` as text; see fetch for the limits and errors."""
    return fetch(url, limit, user_agent)[0]


def robots_allow(url):
    """True when the site's robots.txt lets this script read `url`.

    A site without robots.txt (answer 404 or 410) allows everything. Any
    other error, such as "no access" (401, 403), "too many requests" (429)
    or "the site is down" (5xx, no connection), means the page is not read
    this time; the next run asks again.
    """
    parts = urlsplit(url)
    rules = urllib.robotparser.RobotFileParser()
    try:
        text = download(f"{parts.scheme}://{parts.netloc}/robots.txt",
                        MAX_ROBOTS_BYTES)
    except urllib.error.HTTPError as error:
        if error.code in ROBOTS_MISSING:
            return True   # no such file: no rules
        logger.warning("{}: robots.txt answered {}", parts.netloc, error.code)
        return False
    except (OSError, ValueError) as error:
        logger.warning("{}: robots.txt not read: {}", parts.netloc, error)
        return False
    rules.parse(text.splitlines())
    return rules.can_fetch(USER_AGENT, url)


def kopecks(prices):
    """Checked prices of the panel's fuels in whole kopecks."""
    result = {}
    for fuel in FUELS:
        price = prices.get(fuel)
        if price is not None and MIN_PRICE <= price <= MAX_PRICE:
            result[fuel] = round(price * 100)
    return result


def read_chain(name, pages):
    """The prices of one chain in kopecks, or None when it cannot be read.

    `pages` is a folder with saved pages (<name>.html) to read in place of
    the sites, or None to read the sites.
    """
    url, parser = CHAINS[name]
    try:
        if pages is not None:
            body = (Path(pages) / f"{name}.html").read_text(encoding="utf-8")
        elif not robots_allow(url):
            logger.warning("{}: robots.txt does not allow reading, skipped", name)
            return None
        else:
            body = download(url)
        prices = kopecks(parser(body))
    except (OSError, ValueError) as error:   # network, bad page, bad JSON
        logger.warning("{}: not read: {}", name, error)
        return None
    if not prices:
        logger.warning("{}: no prices found on the page ({})", name, page_summary(body))
        return None
    logger.info("{}: {}", name, prices)
    missing = [fuel for fuel in FUELS if fuel not in prices]
    if missing:   # the chain does not sell it, or its page has changed
        logger.warning("{}: no price for {}", name, ", ".join(missing))
    return prices


def load_previous(path):
    """The chains of an earlier file, or {} when there is none to use."""
    if not path:
        return {}
    try:
        data = json.loads(Path(path).read_text(encoding="utf-8"))
        chains = data["n"] if data.get("v") == FORMAT_VERSION else {}
    except (OSError, ValueError, KeyError, AttributeError):
        logger.warning("the previous file {} is not usable", path)
        return {}
    return chains if isinstance(chains, dict) else {}


def valid_cached_chain(record, now, keep_sec):
    """A checked copy of one chain of the previous file, or None.

    The chain is used only when its time "t" is a whole number, is not in
    the future and is less than `keep_sec` seconds old, and it has at least
    one price of a known fuel within the limits. Other fields are dropped.
    The time is kept as it was, so the panel knows how old the prices are.
    """
    if not isinstance(record, dict):
        return None
    taken = record.get("t")
    # bool is a kind of int in Python, so it is refused by name
    if type(taken) is not int or not 0 <= now - taken < keep_sec:
        return None
    lowest, highest = round(MIN_PRICE * 100), round(MAX_PRICE * 100)
    prices = {fuel: record[fuel] for fuel in FUELS
              if type(record.get(fuel)) is int and lowest <= record[fuel] <= highest}
    return {"t": taken, **prices} if prices else None


def dropped_reason(record, now, keep_sec):
    """Why valid_cached_chain refused `record`, in words for the log."""
    taken = record.get("t") if isinstance(record, dict) else None
    if type(taken) is int and 0 <= taken <= now - keep_sec:
        return (f"they are {(now - taken) / 3600:.1f} hours old, "
                f"the limit is {keep_sec / 3600:g} hours")
    return "the record is not valid"


def merge_chains(names, chains, other, now, keep_sec):
    """The records of `chains`, plus what the file `other` knows better.

    For every chain of `names` the record of `other` is taken when it is
    still usable (see valid_cached_chain) and `chains` has no record of
    that chain or an older one. So a chain that could not be read now
    keeps its last prices for a while, and a newer record is never
    replaced by an older one. Returns a new dictionary.
    """
    merged = dict(chains)
    for name in names:
        old = valid_cached_chain(other.get(name), now, keep_sec)
        if old and (name not in merged or old["t"] > merged[name]["t"]):
            merged[name] = old
            logger.info("{}: kept the prices of the previous file", name)
        elif name in other and name not in merged:
            logger.warning("{}: the previous prices are not kept: {}", name,
                           dropped_reason(other[name], now, keep_sec))
    return merged


def collect(names, pages, previous, now, keep_sec):
    """Read the chains; returns (the "n" part of the file, how many are fresh)."""
    chains = {}
    for name in names:
        prices = read_chain(name, pages)
        if prices:
            chains[name] = {"t": now, **prices}
    return merge_chains(names, chains, previous, now, keep_sec), len(chains)


def file_text(chains, now, source=None):
    """The text of the file for these chains.

    The time of the file is `now`, or the time of its newest chain when
    that is later: the panel skips a chain that is newer than its file.
    `source`, when given, is written as "src": where the numbers come
    from, for anyone who reads the file (the panel does not use it).
    """
    stamp = max([now] + [record["t"] for record in chains.values()])
    data = {"v": FORMAT_VERSION, "t": stamp, "n": chains}
    if source:
        data["src"] = source
    return json.dumps(data, separators=(",", ":"), sort_keys=True) + "\n"


def write_file(out, text):
    """Write the file in one step, so a broken run never leaves half a file.

    The text goes to a temporary file first, which is then put in place.
    """
    temporary = out.with_name(out.name + ".tmp")
    temporary.write_text(text, encoding="utf-8")
    temporary.replace(out)


def parse_args():
    """Read the command line."""
    parser = argparse.ArgumentParser(
        description=__doc__.split("\n")[0],
        epilog="See docs/FUEL_PRICES.md for the file format and the rules.")
    parser.add_argument("--out", required=True, help="file to write, for example fuel.json")
    parser.add_argument("--previous", help="the file written last time: a chain that "
                        "cannot be read now keeps its prices from it")
    parser.add_argument("--only", help="read only these chains, by short name, "
                        "separated by commas (all: " + ",".join(CHAINS) + ")")
    parser.add_argument("--pages", help="folder with saved pages (<chain>.html) to read "
                        "in place of the sites, for trying the readers")
    parser.add_argument("--keep-hours", type=int, default=KEEP_HOURS,
                        help=f"how long a chain keeps its old prices ({KEEP_HOURS})")
    parser.add_argument("--min-chains", type=int, default=1,
                        help="fail, and write nothing, with fewer chains read now (1)")
    return parser.parse_args()


def main():
    """Collect the prices and write the file; returns the exit code."""
    args = parse_args()
    names = args.only.split(",") if args.only else list(CHAINS)
    unknown = [name for name in names if name not in CHAINS]
    if unknown:
        logger.error("unknown chains: {}", ", ".join(unknown))
        return 2
    now = int(time.time())
    chains, fresh = collect(names, args.pages, load_previous(args.previous),
                            now, args.keep_hours * 3600)
    if fresh < args.min_chains:
        logger.error("only {} chains read now, {} needed: nothing written",
                     fresh, args.min_chains)
        return 1
    text = file_text(chains, now)
    write_file(Path(args.out), text)
    logger.success("{}: {} chains ({} read now), {} bytes",
                   args.out, len(chains), fresh, len(text))
    return 0


if __name__ == "__main__":
    sys.exit(main())
