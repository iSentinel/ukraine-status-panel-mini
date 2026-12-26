"""The alert services the relay asks, and how to read their answers.

To add a service: write a reader that returns {(region, district): level}
and add one line to SOURCES. The region is its official number, the
district is its name in lower case, or None when the whole region has the
alert.
"""
import json
import time
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
from typing import Callable, Dict, Optional, Tuple

from protocol import Level

REGIONS_URL = "https://siren.pp.ua/api/v3/regions"
KYIV = 31
# An answer older than this says nothing about the present.
FRESH_S = 30
# Three cities stand next to the regions in the official list, not inside.
CITY_HOME = {
    "564": (12, "запорізький"),
    "926": (17, "миколаївський"),
    "1293": (22, "харківський"),
}
# Crimea and Sevastopol at alerts.in.ua -> Crimea in the official list.
CRIMEA_NUMBERS = {"29": "9999", "30": "9999"}
# The panel stores the district names of NEPTUN, some from before a renaming.
PANEL_NAMES = {
    "новомосковський": "самарівський",
    "новоград-волинський": "звягельський",
    "червоноградський": "шептицький",
}
# Communities next to the front have an alert for months. Such an alert does
# not make the whole district red, but the relay never calls that district
# clear either: the level is UNKNOWN.
LONG_ALERT = timedelta(days=1)

# From the least to the most important when several levels meet.
IMPORTANCE = (Level.CLEAR, Level.UNKNOWN, Level.YELLOW, Level.RED).index

Area = Tuple[int, Optional[str]]
Alerts = Dict[Area, Level]


def district_key(name):
    """Return one spelling of a district name: lower case, one apostrophe."""
    key = name.replace(" район", "").replace("’", "'").strip().lower()
    return PANEL_NAMES.get(key, key)


class Places:
    """Which region and district every official number belongs to."""

    def __init__(self, data):
        """Read the official list of regions (the answer of REGIONS_URL)."""
        self.by_id = {}
        for state in data["states"]:
            number = state["regionId"]
            if number in CITY_HOME:
                self.by_id[number] = CITY_HOME[number]
                continue
            region = int(number)
            self.by_id[number] = (region, None)
            for child in state["regionChildIds"]:
                area = (region, district_key(child["regionName"]))
                self.by_id[child["regionId"]] = area
                for place in child["regionChildIds"]:
                    self.by_id[place["regionId"]] = area
        if (KYIV, None) not in self.by_id.values():
            raise ValueError("the list of regions has no Kyiv")

    def knows(self, region, district):
        """Return True when alerts of this place can be recognised."""
        return (region, district) in self.by_id.values()


def add(alerts, area, level):
    """Note a level; the most important one of an area stays."""
    alerts[area] = max(level, alerts.get(area, Level.CLEAR), key=IMPORTANCE)


def level_of(name):
    """Return the level for its name; an alert without one counts as red."""
    return Level.YELLOW if str(name).lower() == "yellow" else Level.RED


def is_long(kind, started, now):
    """Return True for an alert of one community that lasts over a day."""
    began = datetime.fromisoformat(started)
    return kind.lower() in ("community", "hromada") and now - began > LONG_ALERT


def read_official(data, places, now):
    """Read a list in the form of the official UkraineAlarm service."""
    alerts: Alerts = {}
    for item in data["regions"] if isinstance(data, dict) else data:
        for alert in item["activeAlerts"]:
            if alert["type"] != "AIR":
                continue
            names = [part["alertLevel"] for part in alert.get("activeAlertLevels") or []]
            level = max(map(level_of, names), default=Level.RED)
            if is_long(item["regionType"], alert["lastUpdate"], now):
                level = Level.UNKNOWN
            add(alerts, places.by_id[item["regionId"]], level)
    return alerts


def read_alerts_in_ua(data, places, now):
    """Read the list of alerts.in.ua (/v1/alerts/active.json).

    Regions go by number, districts by name. A place whose district is not
    known counts as the whole region: better one alert too many.
    """
    alerts: Alerts = {}
    for item in data["alerts"]:
        if item["alert_type"] != "air_raid" or item.get("finished_at"):
            continue
        number = str(item["location_oblast_uid"])
        region, _ = places.by_id[CRIMEA_NUMBERS.get(number, number)]
        name = item["location_title"] if item["location_type"] == "raion" \
            else item.get("location_raion")
        district = district_key(name) if name else None
        if item["location_type"] == "oblast" or not places.knows(region, district):
            district = None
        level = level_of(item.get("alert_level"))
        if is_long(item["location_type"], item["started_at"], now):
            level = Level.UNKNOWN
        add(alerts, (region, district), level)
    return alerts


@dataclass
class Source:
    """One alert service and its last answer."""

    name: str
    url: str
    every: int                  # seconds between two requests
    read: Callable
    token_name: str = ""        # environment variable with the personal token
    token: str = field(default="", repr=False)
    alerts: Alerts = field(default_factory=dict)
    good_at: float = float("-inf")   # when the last good answer came

    def accept(self, text, places):
        """Take an answer; raises an error and changes nothing when it is wrong."""
        now = datetime.now(timezone.utc)
        self.alerts = self.read(json.loads(text), places, now)
        self.good_at = time.monotonic()

    def fresh(self):
        """Return True while the last good answer is young enough."""
        return time.monotonic() - self.good_at < FRESH_S


def make_sources(environment):
    """Return the services to ask. One that needs a token is left out without it."""
    sources = [
        Source("siren.pp.ua", "https://siren.pp.ua/api/v3/alerts", 5, read_official),
        Source("dan.org.ua", "https://alerts-api.dan.org.ua/alerts/active", 10, read_official),
        # Its limit is 8-10 requests a minute for one internet address.
        Source("alerts.in.ua", "https://api.alerts.in.ua/v1/alerts/active.json", 12,
               read_alerts_in_ua, "ALERTS_IN_UA_TOKEN"),
    ]
    for source in sources:
        source.token = environment.get(source.token_name, "").strip()
    return [s for s in sources if s.token or not s.token_name]


def level_for(sources, region, district):
    """Return the alert level of one place.

    An alert of any service with a fresh answer counts. CLEAR needs a fresh
    answer without an alert from every service; otherwise the level is
    UNKNOWN. Without a `district` an alert anywhere in the region counts.
    """
    levels = [Level.CLEAR]
    for source in sources:
        if not source.fresh():
            levels.append(Level.UNKNOWN)
            continue
        for (where, part), level in source.alerts.items():
            if where == region and (not district or part in (None, district)):
                levels.append(level)
    return max(levels, key=IMPORTANCE)
