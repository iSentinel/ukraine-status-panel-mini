"""Release-candidate alert/resource observation (issues #83 and #564).

Works for the ESP8266 (Ultra) and the SDC2. Each board has limits of its
own, see LIMITS. A value that a board does not report is "not measured".

Only an alert/resource gate, not full hardware qualification. The BIN
digest is operator-supplied evidence; /api/status reports a source
commit, not the running image digest.
"""

import re

from build_names import KINDS
from image_target import expected
from observe_power import require

INTERVAL = 60
DAY = 86400
MAX_ROWS = DAY // INTERVAL + 1
# Board -> the least free main stack and free memory, in bytes. None: no
# limit is known yet, it has to be measured on the board first.
LIMITS = {
    "esp8266": {"contstk": 900, "lowHeap": 5120},
    "sdc2": {"contstk": None, "lowHeap": None},
}
FRESH_BOOT_MAX = 600
COUNTERS = (
    "uptime", "heap", "maxblk", "lowHeap", "lowBlk", "contstk",
    "miniAlertChecks", "miniAlertGoodChecks", "miniAlertGoodAgeSec",
    "miniAlertLateMaxMs", "miniAlertLateNowMs",
)
FLAGS = ("connected", "synced", "miniDisplayReady", "miniSafeMode")
# The SDC2 may leave these out; the main stack is there only on the ESP8266.
OPTIONAL = ("contstk", "lowHeap", "lowBlk")
# What is kept of each loss of the Wi-Fi: numbers only (docs/LOCAL_API.md).
DROP = ("at", "ms", "addressMs", "reason", "lastReason", "fails", "joins",
        "moves")
DROPS_KEPT = 4  # a status lists only so many last losses
NOT_MEASURED = "not measured"
NO_LIMIT = "no limit yet"
IDENTITY = ("build", "version", "variant", "imageTarget")


def board_of(config):
    """The board of a build name: "sdc2-nopower" is for the "sdc2"."""
    return config["variant"].partition("-")[0]


def policy(variant, version, build, bin_sha256, scenario, late_ms, age_sec):
    """Require an exact clean build and explicit scenario/deadline limits."""
    require(variant in [board + kind for board in LIMITS for kind in KINDS],
            "alert-day supports ESP8266 and SDC2 variants only")
    require(bool(re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", build or "")),
            "expected a full clean source commit")
    require(bool(re.fullmatch(r"[0-9a-f]{64}", bin_sha256 or "")),
            "expected candidate BIN SHA-256")
    require(scenario in ("normal", "slow"), "invalid scenario")
    require(type(late_ms) is int and late_ms > 0, "invalid alert late limit")
    require(type(age_sec) is int and age_sec > 0, "invalid alert age limit")
    return dict(build=build, version=version, variant=variant,
                imageTarget=expected(variant), bin_sha256=bin_sha256,
                scenario=scenario, late_ms=late_ms, age_sec=age_sec)


def wifi_drops(status):
    """The losses of the Wi-Fi in a status of the SDC2, without other fields.

    The firmware (0.6.2 and later) leaves the object out before the first
    loss.
    """
    drops = status.get("miniWifiDrops", {"count": 0, "last": []})
    require(isinstance(drops, dict) and isinstance(drops.get("last"), list)
            and all(isinstance(drop, dict) for drop in drops["last"]),
            "invalid Wi-Fi losses")
    return {"count": drops.get("count"),
            "last": [{k: drop.get(k) for k in DROP} for drop in drops["last"]]}


def capture(status, elapsed, config):
    """Project only allowlisted values; validate identity and sample shape."""
    require(isinstance(status, dict), "expected status object")
    require(status.get("fw") == "USP Mini", "wrong firmware")
    require(all(status.get(k) == config[k] for k in IDENTITY),
            "unexpected firmware identity")
    require(isinstance(status.get("miniAlertError"), str),
            "missing alert error indicator")
    row = {k: status.get(k) for k in (*COUNTERS, *FLAGS)}
    if board_of(config) == "sdc2":
        # The board has no such stack: its 0 is no measurement.
        row["contstk"] = row["contstk"] or None
        row["wifi_drops"] = wifi_drops(status)
    row.update(elapsed=elapsed, alert_error_clear=not status["miniAlertError"],
               evidence=config.copy())
    validate(row, config)
    return row


def is_counter(value):
    """A whole number that fits the 32 bits of the firmware."""
    return type(value) is int and 0 <= value <= 0xFFFFFFFF


def validate_drops(drops):
    """Validate the saved losses of the Wi-Fi of one row."""
    require(isinstance(drops, dict) and set(drops) == {"count", "last"}
            and is_counter(drops["count"]), "invalid Wi-Fi losses")
    require(isinstance(drops["last"], list)
            and len(drops["last"]) == min(drops["count"], DROPS_KEPT)
            and all(isinstance(drop, dict) and set(drop) == set(DROP)
                    and all(map(is_counter, drop.values()))
                    for drop in drops["last"]), "invalid Wi-Fi loss")


def validate(row, config):
    """Validate saved data again; never accept mixed configuration."""
    fields = {*COUNTERS, *FLAGS, "elapsed", "alert_error_clear", "evidence"}
    sdc2 = board_of(config) == "sdc2"
    if sdc2:
        fields.add("wifi_drops")
    require(isinstance(row, dict) and set(row) == fields, "invalid row fields")
    require(row["evidence"] == config, "mixed candidate evidence")
    require(all(is_counter(row[k])
                or sdc2 and k in OPTIONAL and row[k] is None
                for k in COUNTERS), "invalid resource or alert counter")
    if sdc2:
        validate_drops(row["wifi_drops"])
    require(type(row["elapsed"]) is int and 0 <= row["elapsed"] <= DAY + 30,
            "invalid elapsed")
    require(all(type(row[k]) is bool for k in (*FLAGS, "alert_error_clear")),
            "invalid flags")
    require(row["miniAlertGoodChecks"] <= row["miniAlertChecks"],
            "more good checks than started checks")
    require(row["maxblk"] <= row["heap"]
            and (None in (row["lowBlk"], row["lowHeap"])
                 or row["lowBlk"] <= row["lowHeap"]),
            "invalid heap/block relation")


def uptime_jumped(a, b):
    """True when the uptime did not grow with the clock between two rows.

    The panel restarted, or its clock cannot be trusted.
    """
    grown = b["uptime"] - a["uptime"]
    return grown <= 0 or abs(b["elapsed"] - a["elapsed"] - grown) > 15


def transitions(rows):
    """Count incomplete sampling, reboot/clock discontinuity, regressions."""
    gaps = jumps = regressions = 0
    monotonic = ("miniAlertChecks", "miniAlertGoodChecks", "miniAlertLateMaxMs")
    for a, b in zip(rows, rows[1:]):
        dt = b["elapsed"] - a["elapsed"]
        require(dt > 0, "unordered elapsed time")
        gaps += int(not 45 <= dt <= 75)
        jumps += int(uptime_jumped(a, b))
        regressions += int(any(b[k] < a[k] for k in monotonic))
    return gaps, jumps, regressions


def wifi_losses(rows):
    """The losses of the Wi-Fi that ended during the observation.

    A status has the number of losses since the start of the panel and only
    the last few of them. So the growth between two rows tells how many are
    new, and the ones that were no longer listed are counted as "unlisted".

    A restart of the panel starts the number from 0 again, and the losses
    just before it are gone. So where the uptime jumped nothing is counted:
    the two numbers are shown in "unclear", and the count goes on from there.
    """
    seen, unlisted, unclear = [], 0, []
    for a, b in zip(rows, rows[1:]):
        before, now = a["wifi_drops"]["count"], b["wifi_drops"]["count"]
        if uptime_jumped(a, b):
            unclear.append(dict(elapsed=b["elapsed"], before=before, now=now))
            continue
        new = now - before
        require(new >= 0, "fewer Wi-Fi losses without a restart")
        listed = min(new, DROPS_KEPT)
        unlisted += new - listed
        seen += b["wifi_drops"]["last"][-listed:] if listed else []
    return dict(count=len(seen) + unlisted, unlisted=unlisted, losses=seen,
                unclear=unclear,
                longest_ms=max((drop["ms"] for drop in seen), default=0))


def lowest(rows, field):
    """The least value of a field, NOT_MEASURED when no row has one."""
    return min((r[field] for r in rows if r[field] is not None),
               default=NOT_MEASURED)


def resource_gate(value, limit):
    """True or False, or in words why the limit could not be checked."""
    if value == NOT_MEASURED:
        return NOT_MEASURED
    return NO_LIMIT if limit is None else value >= limit


def resources(rows, config):
    """The gates of the stack and the memory, and the figures behind them."""
    limits = LIMITS[board_of(config)]
    stack, heap = lowest(rows, "contstk"), lowest(rows, "lowHeap")
    gates = dict(stack=resource_gate(stack, limits["contstk"]),
                 heap=resource_gate(heap, limits["lowHeap"]))
    figures = dict(min_cont_stack=stack, firmware_low_heap=heap,
                   firmware_low_block=lowest(rows, "lowBlk"))
    if board_of(config) == "sdc2":
        figures["wifi_losses"] = wifi_losses(rows)
    return gates, figures


def summarize(rows, config):
    """Return a conservative gate, not an inferred physical release pass."""
    require(0 < len(rows) <= MAX_ROWS, "invalid observation count")
    for row in rows:
        validate(row, config)
    first, last = rows[0], rows[-1]
    gaps, jumps, regressions = transitions(rows)
    span = last["elapsed"] - first["elapsed"]
    started = last["miniAlertChecks"] - first["miniAlertChecks"]
    good = last["miniAlertGoodChecks"] - first["miniAlertGoodChecks"]
    resource_gates, figures = resources(rows, config)
    late = max(max(r["miniAlertLateMaxMs"], r["miniAlertLateNowMs"])
               for r in rows)
    age = max(r["miniAlertGoodAgeSec"] for r in rows)
    bad_flags = sum(not (r["connected"] and r["synced"] and
                         r["miniDisplayReady"] and r["alert_error_clear"])
                    or r["miniSafeMode"] for r in rows)
    gates = dict(
        coverage=first["elapsed"] == 0 and span >= DAY and len(rows) == MAX_ROWS,
        fresh_boot=first["uptime"] <= FRESH_BOOT_MAX,
        continuity=not (gaps or jumps or regressions),
        health=not bad_flags,
        **resource_gates,
        alert_counts=started > 0 and good == started,
        alert_lateness=late <= config["late_ms"],
        alert_freshness=age <= config["age_sec"],
    )
    passed = all(gate is True for gate in gates.values())
    return dict(status="ALERT_GATES_PASS" if passed else "INCOMPLETE",
                evidence=config, gates=gates, samples=len(rows), duration_sec=span,
                gaps=gaps, uptime_discontinuities=jumps, counter_regressions=regressions,
                alert_started_delta=started, alert_good_delta=good,
                max_alert_late_ms=late, max_alert_age_sec=age,
                unhealthy_samples=bad_flags, hardware_qualified=False,
                running_bin_verified=False, install_authorized=False,
                **figures)
