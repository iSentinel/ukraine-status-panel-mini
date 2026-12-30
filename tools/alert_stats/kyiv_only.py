"""Compare the services for the city of Kyiv only. Reads ./data, writes nothing."""
import re
import sys
from collections import Counter
from datetime import datetime, timedelta
from pathlib import Path
from statistics import median
from zoneinfo import ZoneInfo

from feeds import FEEDS
from report import load, near_break, parse, silent

KYIV, AREA, SAME = ZoneInfo("Europe/Kyiv"), "область: м. Київ", timedelta(minutes=10)
records = load(Path("data"), 60)
events = []
for r in records:
    if r.get("area") != AREA:
        continue
    e = next((e for e in reversed(events) if e["kind"] == r["kind"]
              and r["at"] - e["first"] <= SAME and r["feed"] not in e["seen"]), None)
    if not e:
        e = {"kind": r["kind"], "first": r["at"], "seen": {}, "gap": {}, "official": None}
        events.append(e)
    e["seen"][r["feed"]], e["gap"][r["feed"]] = r["at"], r["gap"]
    if r["kind"] == "start" and r["since"]:
        since = parse(r["since"])
        e["official"] = min(e["official"] or since, since)
own = []   # Kyiv Digital's own times of a change (saved since 29 December)
for r in records:
    m = r["kind"] == "note" and re.search(r"state=(\d) created_at=([\d-]+ [\d:]+)", r["text"])
    if m:
        own.append((m[1], datetime.fromisoformat(m[2]).replace(tzinfo=KYIV)))
for e in events:
    e["break"] = near_break(records, e["first"])
    state = "1" if e["kind"] == "start" else "0"
    e["own"] = next((t for s, t in own if s == state and abs(t - e["first"]) < SAME), None)
used = [e for e in events if not e["break"]]
print("records", records[0]["at"].astimezone(KYIV), "to", records[-1]["at"].astimezone(KYIV))
for kind in ("start", "end"):
    all_ = [e for e in events if e["kind"] == kind]
    print(kind, "all", len(all_), "used", sum(not e["break"] for e in all_),
          "sizes", dict(Counter(len(e["seen"]) for e in all_)))


def line(name, values):
    values = sorted(values)
    if not values:
        return f"{name} -"
    p90 = values[min(len(values) - 1, int(0.9 * len(values)))]
    return (f"{name} n={len(values)} min={values[0]:.0f} median={median(values):.0f} "
            f"p90={p90:.0f} max={values[-1]:.0f}")


for name, feed in FEEDS.items():
    print("\n==", name, "every", feed.every)
    for kind in ("start", "end"):
        mine = [e for e in used if e["kind"] == kind]
        real = [e for e in mine if len(e["seen"]) >= 3]
        seen = [e for e in real if name in e["seen"] and e["gap"][name] <= 3 * feed.every]
        zeros = {"official": lambda e: e["official"], "first": lambda e: e["first"],
                 "kd_own": lambda e: e["own"]}
        for label, zero in zeros.items():
            if label == "official" and kind == "end":
                continue
            pairs = [((e["seen"][name] - zero(e)).total_seconds(), e["gap"][name])
                     for e in seen if zero(e)]
            print(" ", kind, line("from " + label, [a for a, _ in pairs]),
                  "| not earlier than:", line("", [a - g for a, g in pairs]))
        print("  ", kind, "seen first:", sum(e["first"] == e["seen"].get(name) for e in real),
              "of", len(real), "late because of own gap:",
              sum(name in e["seen"] for e in real) - len(seen))
        for e in real:
            if name not in e["seen"] and not silent(records, name, e["first"]):
                print("   MISSED", kind, e["first"].astimezone(KYIV), sorted(e["seen"]))
    gaps = [(r["at"] - parse(r["from"])).total_seconds() for r in records
            if r["feed"] == name and r["kind"] == "gap"]
    print("  gaps", len(gaps), "longest", round(max(gaps, default=0)), "s, together",
          round(sum(gaps)), "s")
print("\nEvents shown by one or two services only:")
for e in events:
    if len(e["seen"]) < 3:
        print(e["kind"], e["first"].astimezone(KYIV), "break" if e["break"] else "",
              {k: str(v.astimezone(KYIV))[11:19] for k, v in e["seen"].items()})
print("\nAll used starts and ends:")
for e in used:
    zero = e["official"] or e["first"]
    print(e["kind"], str(zero.astimezone(KYIV))[5:19], "own", str(e["own"])[11:19],
          {k: round((v - zero).total_seconds()) for k, v in e["seen"].items()})
