"""The optional features of the panel firmware, in one place.

The base of the firmware (alerts, Wi-Fi, clock, weather, settings, web
page, updates) is in every build and has no entry here. Everything a
build can leave out has one entry in FEATURES: its build flag, its name
and the features it cannot work without.

This list says which features exist. Which build has which feature is
set by the flags in platformio.ini, and the default of a flag stays in
the source header that uses it.

Used by tools/gzip_webui.py (the settings page of a build),
tools/firmware_matrix.py (the table in docs/FIRMWARE_MATRIX.md) and
tools/build_custom.py (a build with a chosen set of features).
tests/test_feature_list.py compares the list with the flags in src/, so
a new flag cannot be forgotten.

To add a feature: add its entry here, then follow docs/WEB_PAGE_PARTS.md
if it has settings on the web page.

Needs: Python 3.8+, nothing to install.
"""
from typing import NamedTuple, Tuple


# The short name of a feature is made from its flag: USP_MINI_FUEL_AVERAGE
# is "fuelAverage". These have a name already, from /api/screen.
KNOWN_NAMES = {
    "USP_MINI_SHELLY": "voltage",
    "USP_MINI_ALERT_MAP": "map",
    "USP_MINI_WORLD_CLOCK": "world",
    "USP_MINI_DIAG_SCREEN": "diag",
}


class Feature(NamedTuple):
    """One feature that a build can have or leave out."""

    flag: str                    # build flag: 1 = in the build, 0 = left out
    title: str                   # name for people
    needs: Tuple[str, ...] = ()  # flags of the features it cannot work without

    @property
    def name(self) -> str:
        """The short name for programs and commands, such as "fuel"."""
        first, *rest = self.flag.replace("USP_MINI_", "").lower().split("_")
        usual = first + "".join(word.capitalize() for word in rest)
        return KNOWN_NAMES.get(self.flag, usual)


FEATURES = (
    Feature("USP_MINI_POWER", "Outage schedule and SvitloBot"),
    Feature("USP_MINI_SHELLY", "Shelly voltage screen", ("USP_MINI_POWER",)),
    Feature("USP_MINI_POWER_TOTALS", "Today's totals on the Power screen",
            ("USP_MINI_POWER",)),
    Feature("USP_MINI_HOME_DIAG", "Shelly and SvitloBot diagnostics",
            ("USP_MINI_POWER",)),
    Feature("USP_MINI_MQTT", "MQTT and Home Assistant report"),
    Feature("USP_MINI_WIDGETS", "Home server screen"),
    Feature("USP_MINI_MQTT_WIDGETS", "Home server screen fed over MQTT",
            ("USP_MINI_MQTT", "USP_MINI_WIDGETS")),
    Feature("USP_MINI_CURRENCY", "Currency rates"),
    Feature("USP_MINI_CRYPTO", "Crypto prices"),
    Feature("USP_MINI_FUEL", "Fuel prices and generator cost"),
    Feature("USP_MINI_FUEL_AVERAGE", "Average fuel price row",
            ("USP_MINI_FUEL",)),
    Feature("USP_MINI_SPORTS", "Sports screen"),
    Feature("USP_MINI_EVENTS", "Events and reminders", ("USP_MINI_SPORTS",)),
    Feature("USP_MINI_MEDS", "Medicine reminders", ("USP_MINI_EVENTS",)),
    Feature("USP_MINI_AIDA64", "PC sensors screen (AIDA64)"),
    Feature("USP_MINI_ALERT_MAP", "Alert map of Ukraine"),
    Feature("USP_MINI_ALERT_RELAY", "Own alert server at home"),
    Feature("USP_MINI_NEW_YEAR", "New Year look of the clock screen"),
    Feature("USP_MINI_NEAREST", "Nearest targets"),
    Feature("USP_MINI_WORLD_CLOCK", "World clocks"),
    Feature("USP_MINI_CLOCK_WEATHER", "Weather on the clock screen"),
    Feature("USP_MINI_DIAG_SCREEN", "Panel diagnostics screen"),
    Feature("USP_MINI_SMART_ROTATION",
            "Own time of a screen, pinned screen, screens on an event"),
    Feature("USP_MINI_OWN_SCREENS", "Screens the owner builds"),
    Feature("USP_MINI_THEMES", "Colour themes of the screens"),
    Feature("USP_MINI_TIMER", "Timer"),
    Feature("USP_MINI_SAVING", "Energy saving"),
    Feature("USP_MINI_HISTORY", "Event history"),
    # Counted from the event history.
)

# Flags in src/ that are not features a user would choose.
OTHER_FLAGS = {
    "USP_MINI_TARGETS": "threat details of the alert: part of the base",
    "USP_MINI_MONO_IRAM": "second memory area for monobank on the ESP8266",
    "USP_MINI_BODY_LIMIT": "size limits of web requests",
    "USP_MINI_PORTAL_DIAG": "test counters of the web page",
    "USP_MINI_DIAG_REPORTS": "the diagnostic firmware, which sends reports",
}


def with_dependents(off) -> set:
    """`off` and every feature that cannot work without one of them.

    Example: {"USP_MINI_POWER"} also gives the Shelly screen, today's
    totals and the diagnostics.
    """
    result = set(off)
    while True:
        more = {f.flag for f in FEATURES if result.intersection(f.needs)}
        if more <= result:
            return result
        result |= more
