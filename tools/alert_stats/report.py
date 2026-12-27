"""Turn the saved changes into a table of delays."""
import json
from datetime import datetime, timedelta, timezone
from statistics import median, quantiles
from zoneinfo import ZoneInfo

from feeds import FEEDS

KYIV = ZoneInfo("Europe/Kyiv")
SAME_EVENT = timedelta(minutes=10)   # changes this close are one event
LONG_ALERT = timedelta(hours=24)     # services drop such alerts by own rules


def parse(text):
    """Return a saved time as datetime."""
    return datetime.fromisoformat(text.replace("Z", "+00:00"))


def load(folder, days):
    """Return the records of the last `days` days, oldest first."""
    first = datetime.now(timezone.utc) - timedelta(days=days)
    records = []
    for path in sorted(folder.glob("changes-*.jsonl")):
        for line in path.read_text(encoding="utf-8").splitlines():
            item = json.loads(line)
            item["at"] = parse(item["at"])
            if item["at"] >= first:
                records.append(item)
    return sorted(records, key=lambda item: item["at"])


def group(records):
    """Join the changes of all services that belong to one event."""
    events, latest = [], {}
    for item in records:
        if item["kind"] not in ("start", "end"):
            continue
        since = parse(item["since"]) if item["since"] else None
        if item["kind"] == "end" and since and item["at"] - since > LONG_ALERT:
            continue
        key = (item["area"], item["kind"])
        event = latest.get(key)
        if (not event or item["feed"] in event["seen"]
                or item["at"] - event["first"] > SAME_EVENT):
            event = {"area": key[0], "kind": key[1], "first": item["at"],
                     "official": None, "seen": {}, "late_read": set()}
            latest[key] = event
            events.append(event)
        event["seen"][item["feed"]] = item["at"]
        if item["feed"] in FEEDS and item["gap"] > 3 * FEEDS[item["feed"]].every:
            event["late_read"].add(item["feed"])
        if item["kind"] == "start" and since:
            event["official"] = min(event["official"] or since, since)
    return [event for event in events if len(event["seen"]) > 1]


def silent(records, feed, moment):
    """True when the service was not being read around `moment`."""
    started = [r["at"] for r in records if r["feed"] == feed and r["kind"] == "on"]
    if not started or moment < started[0]:
        return True
    return any(r["feed"] == feed and r["kind"] == "gap"
               and parse(r["from"]) - SAME_EVENT <= moment <= r["at"] for r in records)


def near_break(records, moment):
    """True when the recording was stopped or started around `moment`.

    Some services were not read then, so the comparison would not be fair.
    """
    return any(r["kind"] in ("on", "off") and abs(r["at"] - moment) <= SAME_EVENT
               for r in records)


def break_hours(records):
    """Return the length of every planned break in hours."""
    breaks, stopped = [], None
    for item in records:
        if item["kind"] == "off":
            stopped = item["at"]
        elif stopped and item["kind"] == "on":
            breaks.append((item["at"] - stopped).total_seconds() / 3600)
            stopped = None
    return breaks


def delays(events, feed, kind):
    """Return the delays of one service in seconds.

    A start is counted from the official time, an end from the moment the
    first service showed it.
    """
    result = []
    for event in events:
        if event["kind"] != kind or not FEEDS[feed].counts(event["area"]):
            continue
        if feed not in event["seen"] or feed in event["late_read"]:
            continue
        zero = event["official"] if kind == "start" else event["first"]
        if zero:
            result.append((event["seen"][feed] - zero).total_seconds())
    return result


def describe(values):
    """Return "middle / slow / count" of the delays as text."""
    if not values:
        return "-"
    slow = quantiles(values, n=10, method="inclusive")[8] if len(values) > 1 else values[0]
    return f"{median(values):.0f} / {slow:.0f} / {len(values)}"


def print_report(folder, days, with_list):
    """Print the table, and every event when asked."""
    records = load(folder, days)
    events = [e for e in group(records) if not near_break(records, e["first"])]
    breaks = break_hours(records)
    print(f"Events: {len(events)}, days: {days:g}")
    print(f"Stops of the recording: {len(breaks)}, together {sum(breaks):.1f} h")
    print("Delay in seconds: middle / slowest tenth / number of events")
    print(f"{'service':24}{'start':>18}{'end':>18}{'missed':>8}{'gaps':>6}")
    for name, feed in FEEDS.items():
        missed = sum(name not in e["seen"] and feed.counts(e["area"])
                     and not silent(records, name, e["first"]) for e in events)
        gaps = sum(r["feed"] == name and r["kind"] == "gap" for r in records)
        print(f"{name:24}{describe(delays(events, name, 'start')):>18}"
              f"{describe(delays(events, name, 'end')):>18}{missed:>8}{gaps:>6}")
    if not with_list:
        return
    for event in events:
        zero = event["official"] or event["first"]
        seen = ", ".join(f"{name} {(at - zero).total_seconds():.0f}"
                         for name, at in sorted(event["seen"].items(), key=lambda x: x[1]))
        print(zero.astimezone(KYIV).strftime("%d.%m %H:%M:%S"),
              event["kind"], event["area"], "|", seen)
