"""Explain the files of usp_link_check.py in plain words.

usp_link_check.py writes one line per measurement. This script reads such a
file and tells for each panel: how many requests failed, how long the answers
took, how many pings were lost, whether the panel restarted, and every bad
interval with the most likely reason and what to check next.

It only reads the files: nothing is sent to a panel. A reason is a hint and
not a proof, because the measurements see only short moments. Several files
are read as one; P1 must then be the same panel in all of them. Times are those
of this computer. Needs only Python 3.9 or newer, on Windows, Linux or macOS.

Examples:
    python tools/usp_link_check.py 192.168.1.57 --minutes 60 --page-every 10
    python tools/usp_link_report.py usp-link-20261231-101500.jsonl
    python tools/usp_link_report.py night.jsonl day.jsonl --json
"""
import argparse
from collections import Counter, defaultdict
from datetime import datetime
import json
import math
from pathlib import Path
import sys

STATUS = "/api/status"
ANSWERED = ("OK", "AUTH")   # AUTH: the panel answered and asked for a password
SLOW_MS = 8000              # the settings page waits this long for the status
# Measurements this far apart belong to two different intervals.
GAP_SEC = 300
# The uptime comes in whole seconds, and the clock of the panel runs a little
# faster or slower: its growth may be this far from the clock of this computer.
UPTIME_STEP_SEC = 2
UPTIME_DRIFT = 0.001
PINGS = {"ping32": "short pings", "ping1400": "long pings"}
TIMES = {"tcp_ms": "connection", "first_ms": "first byte", "total_ms": "whole answer"}
# Counters since the start of the panel: what they count.
DROPS = "miniWifiDrops"
COUNTERS = {
    "miniAlertChecks": "alert checks",
    "miniAlertGoodChecks": "good alert checks",
    "miniLink.joins": "Wi-Fi joins asked for by the panel",
    DROPS: "Wi-Fi losses",
}
LOWEST = ("heap", "maxblk", "rssi")

# Reasons of a bad measurement: what it looks like, and what to check next.
REASONS = {
    "away": ("nothing answers, not even pings",
             "Check the power, the address of the panel and the client list of the router. "
             "If the uptime started again, the panel restarted."),
    "no_connection": ("the panel answers pings, but takes no connection",
                      "The web server of the panel is stuck or full. Close other open tabs, "
                      "then compare the uptime and the free memory."),
    "long_packets": ("short pings pass, long ones are lost",
                     "The radio loses long packets. Compare the signal, try another place or "
                     "another access point, and measure a second panel beside it."),
    "busy": ("the connection is there, but the answer starts late or never",
             "The panel was busy, most often with a download. Look at loopDownloadsMaxMs and "
             "miniAlertElapsedMs of the next line in the file."),
    "broken": ("the connection was cut, or the answer came in slowly",
               "Packets were lost or memory ran out. Compare the long pings and lowBlk."),
    "refused": ("the panel answered with an error code",
                "The connection works. 403: a wrong name in the address. 408, 431, 503: "
                "the panel had too much to do."),
    "unknown": ("the request failed, and the pings do not say why",
                "Ping did not work on this computer. Allow it and measure again."),
}


def parse_args():
    """Read the command line (see --help)."""
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+", type=Path, help="JSONL files of usp_link_check.py")
    parser.add_argument("--json", action="store_true", help="print JSON instead of text")
    return parser.parse_args()


def is_number(value):
    """True for a finite number; true and false are not numbers here."""
    return type(value) in (int, float) and math.isfinite(value)


def is_sound(row):
    """True when every field that the report uses has the right kind of value.

    A field may be missing, except those that every measurement has.
    """
    drops = row.get(DROPS, {})
    if not isinstance(drops, dict):
        return False
    texts = [row[key] for key in ("panel", "path", "result")]
    texts += [row[key] for key in (*PINGS, "build") if key in row]
    times = [row["total_ms"]] + [row[key] for key in TIMES if key in row]
    others = [row[key] for key in ("uptime", *LOWEST, *COUNTERS) if key in row and key != DROPS]
    others += [drops["count"]] if "count" in drops else []
    return (all(isinstance(value, str) for value in texts)
            and all(is_number(value) for value in times + others)
            and min(times) >= 0)


def read_rows(path):
    """Read one file. Return its measurements and the number of unusable lines.

    The last line may be cut, when the computer was switched off.
    """
    rows, bad = [], 0
    for line in path.read_text(encoding="utf-8").splitlines():
        try:
            row = json.loads(line)
            row["when"] = datetime.fromisoformat(row["utc"]).astimezone()
            sound = is_sound(row)
        except (ValueError, KeyError, TypeError, OverflowError, RecursionError):
            sound = False
        if sound:
            rows.append(row)
        else:
            bad += 1
    return rows, bad


def reason(row):
    """The likely reason of a bad measurement, a key of REASONS; "" when it is good."""
    slow = row["total_ms"] >= SLOW_MS
    if row["result"] in ANSWERED and not slow:
        return ""
    if row["result"] == "HTTP_ERROR":
        return "refused"
    if row.get("ping32") == "reply" and row.get("ping1400") == "no_reply":
        return "long_packets"
    if "tcp_ms" not in row:
        return {"reply": "no_connection", "no_reply": "away"}.get(row.get("ping32"), "unknown")
    late = row.get("first_ms", row["total_ms"]) >= SLOW_MS / 2
    return "busy" if late else "broken"


def percentile(values, percent):
    """The value that `percent` of the sorted values do not exceed."""
    return values[max(0, -(-len(values) * percent // 100) - 1)]


def durations(rows):
    """Usual, 95 % and longest times of the answered requests, in milliseconds."""
    result = {}
    for key in TIMES:
        values = sorted(row[key] for row in rows if row["result"] in ANSWERED and key in row)
        if values:
            result[key] = {"half": percentile(values, 50), "p95": percentile(values, 95),
                           "max": values[-1]}
    return result


def lost_pings(rows):
    """For each ping size: how many were sent and lost. Without a working ping: nothing."""
    result = {}
    for key in PINGS:
        seen = Counter(row.get(key) for row in rows)
        sent = seen["reply"] + seen["no_reply"]
        if sent:
            result[key] = {"sent": sent, "lost": seen["no_reply"]}
    return result


def counter(row, key):
    """A counter of the panel; Wi-Fi losses are kept one level deeper."""
    return row.get(DROPS, {}).get("count") if key == DROPS else row.get(key)


def uptime_jumped(old, new):
    """True when the uptime did not grow with the clock, or the firmware changed.

    The panel restarted and was then on for longer than before, or the clock of
    this computer was corrected. The panel wrote its uptime at some moment of the
    request, so the length of both requests is allowed on top.
    """
    passed = (new["when"] - old["when"]).total_seconds()
    allowed = UPTIME_STEP_SEC + passed * UPTIME_DRIFT + (old["total_ms"] + new["total_ms"]) / 1000
    return (old.get("build") != new.get("build")
            or abs(new["uptime"] - old["uptime"] - passed) > allowed)


def unclear_interval(old, new):
    """Two answers that cannot be compared: their uptimes and counters as they are."""
    return {"from": old["when"], "to": new["when"], "uptime": [old["uptime"], new["uptime"]],
            "counters": {key: [counter(old, key), counter(new, key)] for key in COUNTERS
                         if (counter(old, key), counter(new, key)) != (None, None)}}


def growth(old, new, key, restarted):
    """How much a counter grew between two answers; None when it is not known."""
    now, before = counter(new, key), counter(old, key)
    if restarted:
        before = 0
    elif before is None and key == DROPS and old.get("build") == new.get("build"):
        before = 0   # the panel leaves this field out until the first loss
    return None if now is None or before is None else max(0, now - before)


def since_start(rows):
    """What changed between the status answers: restarts and grown counters.

    Where the uptime jumped nothing is counted, and the count goes on from there.
    """
    states = [row for row in rows if "uptime" in row]
    restarts, unclear, grown = [], [], Counter()
    for old, new in zip(states, states[1:]):
        restarted = new["uptime"] < old["uptime"]
        if restarted:
            restarts.append(new["when"].isoformat(timespec="seconds"))
        elif uptime_jumped(old, new):
            unclear.append(unclear_interval(old, new))
            continue
        for key in COUNTERS:
            more = growth(old, new, key, restarted)
            if more is not None:
                grown[key] += more
    lowest = {key: min(row[key] for row in states if key in row)
              for key in LOWEST if any(key in row for row in states)}
    return {"restarts": restarts, "unclear": unclear, "grown": dict(grown), "lowest": lowest,
            "builds": sorted({row["build"] for row in states if "build" in row})}


def bad_intervals(rows):
    """Group bad measurements that follow each other."""
    groups, last = [], None
    for row in rows:
        why = reason(row)
        near = last and (row["when"] - last["when"]).total_seconds() <= GAP_SEC
        if why and near and reason(last):
            groups[-1].append(row)
        elif why:
            groups.append([row])
        last = row
    return [{"from": group[0]["when"], "to": group[-1]["when"], "count": len(group),
             "reasons": dict(Counter(map(reason, group)).most_common())} for group in groups]


def together(first, second):
    """Bad intervals of the first panel at a time when the second was bad too."""
    return sum(any(a["from"] <= b["to"] and b["from"] <= a["to"] for b in second)
               for a in first)


def summarize(rows):
    """Everything the report says about one panel."""
    rows = sorted(rows, key=lambda row: row["when"])
    return {
        "from": rows[0]["when"], "to": rows[-1]["when"], "samples": len(rows),
        "failed": sum(row["result"] not in ANSWERED for row in rows),
        "slow": sum(row["total_ms"] >= SLOW_MS for row in rows),
        "times": {name: durations([row for row in rows if (row["path"] == STATUS) == status])
                  for name, status in (("status", True), ("page", False))},
        "pings": lost_pings(rows),
        "panel": since_start(rows),
        "bad": bad_intervals(rows),
    }


def show_times(times):
    """Lines about the length of the answers."""
    for name, values in times.items():
        for key, value in values.items():
            yield (f"  {name}, {TIMES[key]}: usually {value['half']:.0f} ms, "
                   f"95 % within {value['p95']:.0f} ms, longest {value['max']:.0f} ms")


def show_panel(facts):
    """Lines about restarts, counters and the lowest values."""
    yield "  restarts: " + (", ".join(facts["restarts"]) or "none seen")
    for item in facts["unclear"]:
        before, now = item["uptime"]
        yield (f"  not clear {item['from']:%d.%m %H:%M:%S} - {item['to']:%H:%M:%S}: the uptime "
               f"went from {before} to {now} s. The panel restarted, or the clock of this computer "
               "was changed. Not counted:")
        for key, (before, now) in item["counters"].items():
            yield f"    {COUNTERS[key]}: {before} before, {now} after"
    for key, value in facts["grown"].items():
        yield f"  {COUNTERS[key]}: {value}"
    if facts["lowest"]:
        yield "  lowest values: " + ", ".join(f"{k} {v}" for k, v in facts["lowest"].items())
    if facts["builds"]:
        yield "  firmware: " + ", ".join(facts["builds"])


def show_bad(intervals):
    """Lines about every bad interval, then what to check for the reasons found."""
    yield f"  bad intervals: {len(intervals)}"
    for item in intervals:
        why = "; ".join(f"{REASONS[key][0]} ({n})" for key, n in item["reasons"].items())
        yield f"    {item['from']:%d.%m %H:%M:%S} - {item['to']:%H:%M:%S}, {item['count']}: {why}"
    for key in REASONS:
        if any(key in item["reasons"] for item in intervals):
            yield f"  If {REASONS[key][0]}: {REASONS[key][1]}"


def show(name, facts):
    """The text of one panel."""
    yield (f"{name}: {facts['from']:%d.%m.%Y %H:%M} - {facts['to']:%d.%m.%Y %H:%M}, "
           f"{facts['samples']} measurements, {facts['failed']} failed, "
           f"{facts['slow']} took {SLOW_MS // 1000} s or longer")
    yield from show_times(facts["times"])
    for key, ping in facts["pings"].items():
        share = 100 * ping["lost"] / ping["sent"]
        yield f"  {PINGS[key]}: {ping['lost']} of {ping['sent']} lost ({share:.1f} %)"
    if not facts["pings"]:
        yield "  pings: did not work on this computer"
    yield from show_panel(facts["panel"])
    yield from show_bad(facts["bad"])


def show_both(panels):
    """A line about bad intervals that two panels had at the same time."""
    if len(panels) == 2:
        (first, one), (second, two) = panels.items()
        shared = together(one["bad"], two["bad"])
        yield (f"{first} had {shared} of its {len(one['bad'])} bad intervals together with "
               f"{second}.")
        if shared:
            yield "Trouble of both at once points to the router or to this computer."


def main():
    """Print the report. The exit code is 1 when a bad interval was found, 2 without data."""
    args = parse_args()
    panels, unusable = defaultdict(list), 0
    for path in args.files:
        try:
            rows, bad = read_rows(path)
        except (OSError, UnicodeDecodeError) as error:
            print(f"Cannot read {path}: {error}", file=sys.stderr)
            return 2
        unusable += bad
        for row in rows:
            panels[row["panel"]].append(row)
    if not panels:
        print("No measurements in the files.", file=sys.stderr)
        return 2
    report = {name: summarize(rows) for name, rows in sorted(panels.items())}
    if args.json:
        print(json.dumps({"panels": report, "unusable_lines": unusable}, default=str, indent=2))
    else:
        for name, facts in report.items():
            print(*show(name, facts), sep="\n")
        for line in show_both(report):
            print(line)
        if unusable:
            print(f"{unusable} lines could not be read and were left out.")
    return 1 if any(facts["bad"] for facts in report.values()) else 0


if __name__ == "__main__":
    raise SystemExit(main())
