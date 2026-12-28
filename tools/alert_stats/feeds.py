"""The alert services and how to read the list of alerts of each one.

To add a service: write a small reader that returns {area: official start
time or None} and add one line to FEEDS. An area is written as
"область: <name>" (a whole region, or any place in it) or "район: <name>".
"""
import json
import re
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from typing import Callable

REGIONS_URL = "https://siren.pp.ua/api/v3/regions"
# Three cities are listed next to the regions, not inside them.
CITY_HOME = {
    "564": ("Запорізька область", "Запорізький"),
    "926": ("Миколаївська область", "Миколаївський"),
    "1293": ("Харківська область", "Харківський"),
}
KYIV_NAMES = {"Київ", "місто Київ", "м. Київ"}
COMMUNITY = " територіальна громада"
ANSWER = "answer:"   # starts the saved numbers of Kyiv Digital


class Places:
    """Names of regions, districts and communities, and what is inside what."""

    def __init__(self, data):
        """Build the lookup tables from the answer of REGIONS_URL."""
        self.regions = set()
        self.by_id = {}     # id -> (region, district or None)
        self.by_name = {}   # (region, name of a place) -> district
        for state in data["states"]:
            if state["regionId"] in CITY_HOME:
                self._add(state, *CITY_HOME[state["regionId"]])
                continue
            region = region_name(state["regionName"])
            self.regions.add(region)
            self.by_id[state["regionId"]] = (region, None)
            for child in state.get("regionChildIds", []):
                district = child["regionName"].replace(" район", "")
                self._add(child, region, district)
                for place in child.get("regionChildIds", []):
                    self._add(place, region, district)

    def _add(self, item, region, district):
        """Remember one place and all the names it goes by."""
        self.by_id[item["regionId"]] = (region, district)
        for name in item["regionName"].split(" та "):
            name = name.replace(" район", "").replace(COMMUNITY, "")
            self.by_name[(region, name)] = district

    def areas(self, region, district, since=None):
        """Return the areas that one alert covers."""
        region = region_name(region)
        found = {}
        if region in self.regions:
            found[f"область: {region}"] = since
        if district:
            found[f"район: {district}"] = since
        return found


def region_name(name):
    """Return one spelling for the city of Kyiv; other names stay as they are."""
    return "м. Київ" if name in KYIV_NAMES else name


def merge(found, more):
    """Add areas to `found`; an area listed twice keeps its earliest start."""
    for area, since in more.items():
        old = found.get(area)
        found[area] = min(old, since) if old and since else old or since


def is_long_community(kind, start):
    """True for a community whose alert is older than a day.

    Some communities near the front have an alert for months. The other
    services leave them out; with them the whole district would never end.
    """
    day_ago = (datetime.now(timezone.utc) - timedelta(days=1)).isoformat()
    return kind.lower() == "community" and start < day_ago


def read_official(text, places):
    """Read a list in the form of the official UkraineAlarm service."""
    data = json.loads(text)
    found = {}
    for item in data["regions"] if isinstance(data, dict) else data:
        starts = [a["lastUpdate"] for a in item["activeAlerts"] if a["type"] == "AIR"]
        if starts and is_long_community(item["regionType"], min(starts)):
            continue
        if starts and item["regionId"] in places.by_id:
            merge(found, places.areas(*places.by_id[item["regionId"]], min(starts)))
    return found


def read_neptun(text, places):
    """Read the alert list of NEPTUN."""
    data = json.loads(text)
    found = {}
    for item in data["raions"]:
        district = item["name"].replace(" район", "")
        merge(found, places.areas(item["oblast"], district, item["since"]))
    for item in data["oblasts"]:
        merge(found, places.areas(item["name"], None, item["since"]))
    return found


def read_report(text, places):
    """Read section 3 of the public text report of alerts.in.ua."""
    section = text.split("## 3.", 1)[1].split("\n## ", 1)[0]
    found = {}
    for line in section.splitlines():
        head, _, rest = line.partition("affected:")
        title = re.match(r"\*\*[^*]*\(([^()]*)\)\*\*", head)
        if not title:
            continue
        region = region_name(title.group(1))
        merge(found, places.areas(region, None))
        for name in re.findall(r"\(([^()]*)\)", rest.split("The most recent", 1)[0]):
            merge(found, places.areas(region, places.by_name.get((region, name))))
    return found


def read_states(text, places):
    """Read the lists of JAAM and Ubilling: regions only."""
    found = {}
    for name, state in json.loads(text)["states"].items():
        if state["alertnow"]:
            merge(found, places.areas(name, None, state.get("changes")))
    return found


def read_tryvoha(text, places):
    """Read the alert list of tryvoha.online."""
    data = json.loads(text)
    if data["stale"]:   # its own source is silent: the list may be old
        raise ValueError("the service says that its data is old")
    found = {}
    for item in data["alerts"]:
        place = places.by_id.get(str(item["id"]))   # the official numbers
        if place and not is_long_community(item["type"], item["started_at"]):
            merge(found, places.areas(*place, item["started_at"]))
    return found


def read_kyiv(text, places):
    """Read the answer of Kyiv Digital: the city of Kyiv only."""
    state = re.search(r"<state>(\d)</state>", text)
    if not state:
        raise ValueError("no state in the answer")
    return places.areas("м. Київ", None) if state.group(1) == "1" else {}


def kyiv_notes(text):
    """Return the causes that Kyiv Digital names now and its own numbers.

    The line that starts with ANSWER is saved again whenever one of the
    numbers changes: it shows how they follow the alert and its causes.
    """
    causes = re.search(r"<causes>(.*?)</causes>", text, re.DOTALL)
    names = re.findall(r"<item>([^<]+)</item>", causes.group(1)) if causes else []
    numbers = [f"{key}={value}" for key in ("state", "created_at", "total_alerts")
               for value in re.findall(rf"<{key}>([^<]*)</{key}>", text)]
    line = " ".join([ANSWER, *numbers, "causes=" + ",".join(names)])
    return {line: line} | {name: name for name in names}


def ballistic_messages(text):
    """Return the messages about ballistic missiles in the alerts.in.ua report.

    The key is the link to the message, so an edited text is not a new message.
    """
    section = text.partition("LAST THREAT MESSAGES")[2].partition("\n## ")[0]
    found = {}
    for line in section.splitlines():
        if line.startswith("- ") and "ballistic" in line.lower():
            link = re.search(r"\]\((https?://[^)]+)\)", line)
            found[link.group(1) if link else line] = line[2:]
    return found


@dataclass(frozen=True)
class Feed:
    """One service: its page, the seconds between reads, and its reader."""

    url: str
    every: int
    read: Callable
    covers: str = ""   # areas it can show start with this text ("": all)
    shift: int = 0     # start this many seconds later than the others
    notes: Callable | None = None   # finds words about the kind of threat

    def counts(self, area):
        """True when a change in this area belongs to the numbers of the service.

        A district and its region change together, so a service that knows
        districts is measured by districts (and by Kyiv, which has none).
        """
        if self.covers:
            return area.startswith(self.covers)
        return area.startswith("район:") or area == "область: м. Київ"


UBILLING = "https://ubilling.net.ua/aerialalerts/?source="
# The panels at home share one internet address with this program, and the
# services count requests per address. So the pauses here are longer than the
# services allow, to leave room for the panels.
FEEDS = {
    "NEPTUN": Feed("https://neptun.in.ua/api/v1/alerts", 10, read_neptun),
    "siren.pp.ua": Feed("https://siren.pp.ua/api/v3/alerts", 10, read_official),
    "alerts.in.ua": Feed("https://api.alerts.in.ua/v3/alerts/active.md", 10, read_report,
                         notes=ballistic_messages),
    "dan.org.ua": Feed("https://alerts-api.dan.org.ua/alerts/active", 20, read_official),
    "JAAM": Feed("https://jaam.net.ua/alerts_statuses_v2.json", 40, read_states, "область:"),
    "Ubilling Klymenko": Feed(UBILLING + "klimenko", 20, read_states, "область:"),
    "Ubilling alerts.in.ua": Feed(UBILLING + "aiu", 20, read_states, "область:", 10),
    # Its answers are kept for 30 seconds, so reading more often gives nothing.
    "tryvoha.online": Feed("https://tryvoha.online/api/v1/alerts", 30, read_tryvoha),
    "Kyiv Digital": Feed("https://kyiv.digital/open-api/air-alert/state", 30, read_kyiv,
                         "область: м. Київ", notes=kyiv_notes),
}
