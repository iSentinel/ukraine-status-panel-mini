"""Release-candidate ESP8266 alert/resource observation (issue #83).

Only an alert/resource gate, not full hardware qualification. The BIN
digest is operator-supplied evidence; /api/status reports a source
commit, not the running image digest.
"""

import re

from image_target import expected
from observe_power import require

INTERVAL = 60
DAY = 86400
MAX_ROWS = DAY // INTERVAL + 1
STACK_MIN = 900
HEAP_MIN = 5120
FRESH_BOOT_MAX = 600
COUNTERS = (
    "uptime", "heap", "maxblk", "lowHeap", "lowBlk", "contstk",
    "miniAlertChecks", "miniAlertGoodChecks", "miniAlertGoodAgeSec",
    "miniAlertLateMaxMs", "miniAlertLateNowMs",
)
FLAGS = ("connected", "synced", "miniDisplayReady", "miniSafeMode")
IDENTITY = ("build", "version", "variant", "imageTarget")


def policy(variant, version, build, bin_sha256, scenario, late_ms, age_sec):
    """Require an exact clean build and explicit scenario/deadline limits."""
    require(variant in ("esp8266", "esp8266-noshelly", "esp8266-nopower"),
            "alert-day supports ESP8266 variants only")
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


def capture(status, elapsed, config):
    """Project only allowlisted values; validate identity and sample shape."""
    require(isinstance(status, dict), "expected status object")
    require(status.get("fw") == "USP Mini", "wrong firmware")
    require(all(status.get(k) == config[k] for k in IDENTITY),
            "unexpected firmware identity")
    require(isinstance(status.get("miniAlertError"), str),
            "missing alert error indicator")
    row = {k: status.get(k) for k in (*COUNTERS, *FLAGS)}
    row.update(elapsed=elapsed, alert_error_clear=not status["miniAlertError"],
               evidence=config.copy())
    validate(row, config)
    return row


def validate(row, config):
    """Validate saved data again; never accept mixed configuration."""
    fields = {*COUNTERS, *FLAGS, "elapsed", "alert_error_clear", "evidence"}
    require(isinstance(row, dict) and set(row) == fields, "invalid row fields")
    require(row["evidence"] == config, "mixed candidate evidence")
    require(all(type(row[k]) is int and 0 <= row[k] <= 0xFFFFFFFF
                for k in COUNTERS), "invalid resource or alert counter")
    require(type(row["elapsed"]) is int and 0 <= row["elapsed"] <= DAY + 30,
            "invalid elapsed")
    require(all(type(row[k]) is bool for k in (*FLAGS, "alert_error_clear")),
            "invalid flags")
    require(row["miniAlertGoodChecks"] <= row["miniAlertChecks"],
            "more good checks than started checks")
    require(row["maxblk"] <= row["heap"] and row["lowBlk"] <= row["lowHeap"],
            "invalid heap/block relation")


def transitions(rows):
    """Count incomplete sampling, reboot/clock discontinuity, regressions."""
    gaps = jumps = regressions = 0
    monotonic = ("miniAlertChecks", "miniAlertGoodChecks", "miniAlertLateMaxMs")
    for a, b in zip(rows, rows[1:]):
        dt = b["elapsed"] - a["elapsed"]
        du = b["uptime"] - a["uptime"]
        require(dt > 0, "unordered elapsed time")
        gaps += int(not 45 <= dt <= 75)
        jumps += int(du <= 0 or abs(dt - du) > 15)
        regressions += int(any(b[k] < a[k] for k in monotonic))
    return gaps, jumps, regressions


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
    stack = min(r["contstk"] for r in rows)
    heap = min(r["lowHeap"] for r in rows)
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
        stack=stack >= STACK_MIN, heap=heap >= HEAP_MIN,
        alert_counts=started > 0 and good == started,
        alert_lateness=late <= config["late_ms"],
        alert_freshness=age <= config["age_sec"],
    )
    return dict(status="ALERT_GATES_PASS" if all(gates.values()) else "INCOMPLETE",
                evidence=config, gates=gates, samples=len(rows), duration_sec=span,
                gaps=gaps, uptime_discontinuities=jumps, counter_regressions=regressions,
                alert_started_delta=started, alert_good_delta=good,
                max_alert_late_ms=late, max_alert_age_sec=age,
                min_cont_stack=stack, firmware_low_heap=heap,
                firmware_low_block=min(r["lowBlk"] for r in rows),
                unhealthy_samples=bad_flags, hardware_qualified=False,
                running_bin_verified=False, install_authorized=False)
