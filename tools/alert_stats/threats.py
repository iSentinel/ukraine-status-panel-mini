"""Show what kind of threat the services named during the alerts in Kyiv."""
from datetime import datetime, timedelta, timezone

from feeds import ANSWER
from report import KYIV, group, load, near_break

KYIV_AREA = "область: м. Київ"
CAUSES_FEED = "Kyiv Digital"
MESSAGES_FEED = "alerts.in.ua"
EARLY = timedelta(minutes=10)   # a message can come before the alert


def kyiv_alerts(records):
    """Return (start, end) of every alert in Kyiv; the end may be the present.

    Only alerts after both services began to be watched are taken.
    """
    watched = {}
    for item in records:
        if item["kind"] == "notes":
            watched.setdefault(item["feed"], item["at"])
    if len(watched) < 2:
        return []
    events = [e for e in group(records) if e["area"] == KYIV_AREA]
    ends = [e["first"] for e in events if e["kind"] == "end"]
    alerts = []
    for event in events:
        start = event["official"] or event["first"]
        if (event["kind"] == "start" and start > max(watched.values())
                and not near_break(records, event["first"])):
            end = min((e for e in ends if e > start), default=datetime.now(timezone.utc))
            alerts.append((start, end))
    return alerts


def notes_between(records, feed, first, last):
    """Return the saved words of one service between two moments."""
    return [r for r in records if r["kind"] == "note" and r["feed"] == feed
            and first <= r["at"] <= last and not r["text"].startswith(ANSWER)]


def print_threats(folder, days):
    """Print the causes and the ballistic messages of every alert in Kyiv."""
    records = load(folder, days)
    alerts = kyiv_alerts(records)
    lines, named, warned, both = [], 0, 0, 0
    for start, end in alerts:
        causes = notes_between(records, CAUSES_FEED, start, end)
        messages = notes_between(records, MESSAGES_FEED, start - EARLY, end)
        ballistic = any(c["text"] == "ballistic" for c in causes)
        named += ballistic
        warned += bool(messages)
        both += ballistic and bool(messages)
        lines.append(f"{start.astimezone(KYIV):%d.%m %H:%M:%S}, "
                     f"{(end - start).total_seconds() / 60:.0f} min")
        for title, notes in (("cause", causes), ("message", messages)):
            lines += [f"  {title} ({(n['at'] - start).total_seconds():+.0f} s): {n['text']}"
                      for n in notes]
    print(f"\nKyiv alerts with a recorded kind of threat: {len(alerts)}")
    print(f"Ballistic named by {CAUSES_FEED}: {named}, "
          f"in messages of {MESSAGES_FEED}: {warned}, by both: {both}")
    print("\n".join(lines))
