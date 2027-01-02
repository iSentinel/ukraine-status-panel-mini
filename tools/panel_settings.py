"""Compare the settings of several panels and name them in plain words.

Used by tools/panels.py. Works on the ordinary settings copy of a panel
(GET /api/export), which holds no passwords and no keys. Nothing here
talks to a panel.
"""

import json

# Shown for a panel whose settings do not have the setting at all: its
# firmware is older, or was built without that function.
MISSING = "(this firmware does not have it)"

# Plain names of the settings. The key is the place of the setting in the
# settings copy. A setting that is not in this list (added by a newer
# firmware) is still compared and shown under its own key.
NAMES = {
    "hostname": "Network name in the settings",
    "wifi": "Saved Wi-Fi networks",
    "staSsid": "Main Wi-Fi network",
    "staPassSet": "Main Wi-Fi network has a password",
    "apSsid": "Name of the setup hotspot",
    "apPassSet": "Setup hotspot has a password",
    "mode": "Mode",
    "brightness": "Brightness, %",
    "autoBrightness": "Brightness by the light sensor",
    "backlightInverted": "Backlight control is inverted",
    "rotation": "Picture turned (quarter turns)",
    "clock.tz": "Time zone",
    "clock.tzPosix": "Time zone rule",
    "clock.lang": "Screen language",
    "clock.weatherCity": "Weather place from the list (number)",
    "clock.weatherLocation": "Weather place found by search",
    "clock.weather2Location": "Second weather place",
    "clock.lat": "Latitude of the weather place",
    "clock.lon": "Longitude of the weather place",
    "clock.miniWeatherLayout": "Look of the weather screen",
    "clock.miniWeatherMotion": "Moving weather picture",
    "clock.miniWeatherLines": "Lines on the weather screen (sum of numbers)",
    "clock.miniForecastDays": "Days of forecast",
    "clock.miniAirOn": "Air quality",
    "clock.miniScreenList": "Screens: order, switched off (-), own seconds",
    "clock.miniScreens": "Screens switched on",
    "clock.miniScreenOrder": "Order of the screens",
    "clock.miniRotateSec": "Time of one screen, seconds",
    "clock.miniOwn": "Own screens",
    "clock.miniRotation": "Own screen times, pinned screen, events",
    "clock.miniAlerts": "Air raid alerts",
    "clock.miniAlertRegion": "Alert region (number)",
    "clock.miniDistrict": "Alert district",
    "clock.miniMap": "Views of the alert map",
    "clock.miniOffAbroad": "Switched off by the web page abroad (number)",
    "clock.miniAlertPriority": "Alert takes the whole screen",
    "clock.miniAlertInRotation": "Alert as one of the screens",
    "clock.miniAlertDuration": "Show how long the alert lasts",
    "clock.miniAlertFrame": "Alert frame around the other screens",
    "clock.miniDotsOff": "Status dots taken away (sum of numbers)",
    "clock.miniTheme": "Colour theme of the screens (number)",
    "clock.miniTimeFormat": "Time format",
    "clock.miniDateFormat": "Date format",
    "clock.miniSecondsPosition": "Place of the seconds",
    "clock.miniClockFace": "Look of the clock (number)",
    "clock.miniBackground": "Background colour",
    "clock.miniClockColors": "Clock colour",
    "clock.miniCurrency": "Currency screen",
    "clock.miniFuel": "Fuel chains (sum of numbers)",
    "clock.miniPower": "Outage schedule",
    "clock.miniPowerLayout": "Look of the outage schedule",
    "clock.miniPowerLargeCells": "Outage schedule: large cells",
    "clock.miniPowerShowProgress": "Outage schedule: progress bar",
    "clock.miniPowerShowNote": "Outage schedule: note",
    "clock.miniShelly": "Shelly meter",
    "clock.miniSvitlobot": "SvitloBot",
    "clock.clock2": "Second clock",
    "clock.worldClocks": "World clocks",
    "clock.nightEnabled": "Night brightness",
    "clock.nightStart": "Night starts",
    "clock.nightEnd": "Night ends",
    "clock.nightLevel": "Brightness at night, %",
    "clock.miniCurfewOn": "Curfew note",
    "clock.miniCurfewStart": "Curfew starts",
    "clock.miniCurfewEnd": "Curfew ends",
    "clock.sunEnabled": "Brightness by sunrise and sunset",
    "clock.sunLow": "Brightness after sunset, %",
    "clock.sunRise": "Length of the sunrise, minutes",
    "clock.sunSet": "Length of the sunset, minutes",
    "clock.sunOverlap": "Night brightness or the sun goes first (number)",
    "clock.miniBetaUpdates": "Offer test versions",
    "display": "Screen colours",
    "auth": "Web page login",
    "mqtt": "MQTT",
    "aida64": "AIDA64 (computer readings)",
    "aida64.limits": "AIDA64: yellow and red level",
    "hub": "USP Hub",
    "alertRelay": "Own alert server",
    "aida64.largeTemperature": "AIDA64: temperature in large digits",
}

# Settings that belong to one device: its name, its screen and its own
# MQTT topic. They are often different on purpose, so they are shown apart.
DEVICE_SETTINGS = (
    "hostname",
    "brightness",
    "autoBrightness",
    "backlightInverted",
    "rotation",
    "display",
    "mqtt.topic",
)

# Groups shown as one value: their parts make no sense one by one.
WHOLE = ("clock.weatherLocation", "clock.weather2Location")

# Screen numbers in "miniScreens" (bit numbers) and "miniScreenOrder",
# as in src/MiniRotation.h (enum Page, kAlertPageMask and pageName()).
SCREENS = {
    0: "time",
    1: "weather",
    2: "aida64",
    3: "power",
    4: "voltage",
    5: "currency",
    6: "crypto",
    7: "alert",
    8: "svitlobot",
    9: "fuel",
    10: "weather2",
    11: "world",
    12: "sports",
    13: "diag",
    14: "map",
    15: "widgets",
    16: "own1",
    17: "own2",
}


def check(copy):
    """Make sure that `copy` can be compared and shown.

    Raises ValueError when it is not a settings copy of this firmware or
    a part used below has a wrong type. Text that JSON cannot nest any
    deeper raises RecursionError here, not later.
    """
    if not isinstance(copy.get("clock"), dict):
        raise ValueError("this is not a panel with USP Mini")
    mqtt = copy.get("mqtt", {})
    if not isinstance(mqtt, dict):
        raise ValueError('wrong value of "mqtt" in the settings')
    for key, kind in (("host", str), ("topic", str), ("port", int)):
        if not isinstance(mqtt.get(key, kind()), kind):
            raise ValueError(f'wrong value of "mqtt.{key}" in the settings')
    json.dumps(flatten(copy))


def flatten(settings, path=""):
    """Turn nested settings into one flat dictionary.

    {"clock": {"lang": "uk"}} becomes {"clock.lang": "uk"}. Lists and the
    groups in WHOLE stay one value.
    """
    flat = {}
    for key, value in settings.items():
        place = f"{path}.{key}" if path else key
        if isinstance(value, dict) and place not in WHOLE:
            flat.update(flatten(value, place))
        else:
            flat[place] = value
    return flat


def differences(copies):
    """Find the settings that are not the same in all `copies`.

    Args:
        copies: a list of settings copies, one for each panel.

    Returns:
        dict: the key of each differing setting and a list with its value
        on each panel, in the order of `copies` (MISSING where a panel
        does not have it).
    """
    flat = [flatten(copy) for copy in copies]
    keys = dict.fromkeys(key for one in flat for key in one)
    rows = {}
    for key in keys:
        values = [one.get(key, MISSING) for one in flat]
        # Compared as text: for Python alone True and 1 are the same.
        if len({json.dumps(value, sort_keys=True) for value in values}) > 1:
            rows[key] = values
    return rows


def belongs_to_device(key):
    """True for a setting that is often different on purpose."""
    return any(
        key == own or key.startswith(own + ".") for own in DEVICE_SETTINGS
    )


def setting_name(key):
    """The plain name of a setting, with its key in brackets.

    A part of a named group gets the name of the group:
    "mqtt.port" is "MQTT: port (mqtt.port)".
    """
    if key in NAMES:
        return f"{NAMES[key]} ({key})"
    group, _, part = key.rpartition(".")
    if group in NAMES:
        return f"{NAMES[group]}: {part} ({key})"
    return key


def screen_names(numbers):
    """Names of the screens with these numbers, in the same order."""
    return ", ".join(SCREENS.get(n, f"screen {n}") for n in numbers)


def value_text(key, value):
    """One value of a setting as text for a person."""
    if value is MISSING:
        return MISSING
    if key == "clock.miniScreens" and isinstance(value, int):
        return screen_names(n for n in range(32) if value >> n & 1)
    if key == "clock.miniScreenOrder" and isinstance(value, list) \
            and all(isinstance(number, int) for number in value):
        return screen_names(value)
    if value is None or value == "" or value == []:
        return "(empty)"
    if isinstance(value, bool):
        return "yes" if value else "no"
    # JSON also makes line breaks and other control characters visible.
    text = json.dumps(value, ensure_ascii=False)
    return text[1:-1] if isinstance(value, str) else text


def shared_topics(copies):
    """MQTT topics typed by hand that more than one panel writes to.

    `copies` are settings copies that passed check().

    Two panels with one topic on one MQTT server overwrite each other's
    values in the smart home. An empty topic is the automatic one, which
    is different on every panel.
    """
    used = []
    for copy in copies:
        mqtt = copy.get("mqtt", {})
        if mqtt.get("enabled") and mqtt.get("topic"):
            used.append((mqtt.get("host"), mqtt.get("port"), mqtt["topic"]))
    return sorted({one[-1] for one in used if used.count(one) > 1})
