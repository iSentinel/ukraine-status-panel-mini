# Sports and events — future proposal

Status: **IDEA / DEFERRED / P3 (low priority)**, owner requested 2026-12-16.
No implementation, release commitment, supported provider or hardware
qualification is implied. Do not start automatically after this PR merges.
Finish 0.6.1 reliability, stack investigation (#57), OTA (#42), tooling
(#51, #54), and the agreed roadmap first. Weather/Clock/Rates PR #58 is
independent. A separate owner-approved task and resource review are required
before implementation. No sports feature is a release blocker.

Update 2026-12-17: the owner asked for the feature. The first step is
implemented (EVT-01, SPT-01 and the countdown of SPT-02): the "Formula 1"
screen, the collector and its file are described in
[../SPORTS.md](../SPORTS.md). The rest of this proposal stays deferred.

Update 2026-12-24: the owner asked for the rest of the group. Results,
standings and football (SPT-03, SPT-04) are implemented, and so are the
owner's events and reminders (EVT-02, EVT-03, SPT-02 without the idle
hide), described in [../EVENTS.md](../EVENTS.md).

## Scope and display

Start with Formula 1 schedules and a local countdown. Later consider results,
driver/constructor standings, favourite teams/drivers, sprint weekends,
session reminders (15/30/60 minutes), weekend-only display and auto-hide when
there are no upcoming events. All times are converted from UTC to the panel
time zone. Schedule revisions and cancellations must replace old records.
Do not infer a live race or finish from a scheduled start.

Illustrative 240x240 layouts (not actual fixtures/results; preserve the
existing alert footer and frame below/around content):

| Screen | Content above alert footer |
|---|---|
| F1 schedule | GP title, next session, countdown, up to five session rows |
| F1 results | GP title, top five drivers, classified result/gap |
| F1 standings | Top five names and points, compact bars |
| Team sport | Competition, teams, score, period/status, freshness |
| Generic event | Event title, local date/time, countdown |

Keep one optional Sports & Events page with selectable subviews, rather
than spending a rotation slot and duplicate renderer per sport. Existing
screen IDs/order remain unchanged. Before adding a new ID, audit the packed
four-bit order and 16-bit mask in MiniRotation.h; document migration,
downgrade, disabled builds and default-off behavior. Do not allocate an ID
or change the schema in this proposal.

## Future Web UI

Sports & Events: enable source, choose sport/competition/team, select
schedule/results/standings, reminders, hide idle screen and display order.
Use existing localization (UK/RU/EN), time zone and rotation conventions.
Show provider availability and last successful update. Unsupported features
are hidden; no request when the screen is disabled. Reminders are optional,
never override air alerts, never imitate official alerts, and do not replay
after reboot or stale data. Later consider local calendars, birthdays,
holidays, Home Assistant events, personal reminders and game/movie releases.
Private calendars must remain local, opt-in and never be committed to GitHub.

## Data architecture and candidate providers

Prefer a bounded normalized HTTPS feed, analogous to the fuel collector:
provider -> scheduled collector/cache -> compact JSON -> existing panel
network scheduler -> cache/render. Public sports schedules can be collected
by GitHub Actions or a hosted service; a private/local server is optional,
not a mandatory extra service. Never expose provider credentials in firmware,
public feeds or logs. A direct provider adapter is an alternative only if
measured to fit. Verify terms, redistribution rights, rate limits, availability,
authentication and supported competitions at implementation time.

| Candidate | Intended use |
|---|---|
| [Jolpica F1](https://github.com/jolpica/jolpica-f1) | Schedule, results, standings |
| [OpenF1](https://openf1.org/docs/) | Optional session statistics, subject to access terms |
| [Football-Data](https://www.football-data.org/) | Club/league fixtures and results, subject to plan/API key |
| ICS / local JSON | Optional generic events; local parsing/normalization upstream |

Other candidate sports: MotoGP, WRC, WEC, IndyCar, football (including
Ukraine national team), NBA, EuroLeague, NHL, tennis, biathlon, boxing,
Olympics and esports. Provider feasibility for these is unverified;
no live-score or telemetry entitlement is assumed.

Illustrative versioned feed (schema not final):

```json
{
  "schema": 1,
  "generatedAt": 1800000000,
  "expiresAt": 1800003600,
  "events": [
    {"id": "demo-f1-race", "sport": "f1", "title": "Example GP",
     "start": 1800001800, "status": "scheduled"}
  ]
}
```

Bound decoded payload to a measured target of 1–4 KiB, cap event count,
text bytes and nesting, validate enum/types/timestamps/UTF-8, reject
truncated/oversize or inconsistent feeds atomically. Cache last good
snapshot with explicit freshness; stale scores must not look live. Countdown
uses the device clock and needs no polling per second. Never display a
countdown as reliable before clock sync. No duplicate fetch per subview.
Use a compact fixed/bounded representation, no whole-season data on device.
ESP8266: schedule/countdown first. ESP32: optional richer views if measured;
no unqualified support promise for any board.

Proposed cadence (not a commitment): 6 h when no nearby event, 1 h within
24 h, 5 min within 1 h, optional 1–5 min during an event if permitted and
measured. Apply per-provider limits, backoff with jitter, bounded timeout
and low-priority scheduler; only fetch when eligible, no burst on toggles.
Defer sports while alerts are active or memory/network priority denies work.
No change to TLS verification, WifiReserve/TlsGate thresholds or alert
priority. A sports failure must not block weather, power or alerts.

## Deferred work items

| ID | Scope | Status |
|---|---|---|
| EVT-01 | Bounded event schema, cache and collector fixtures | Done (docs/SPORTS.md) |
| SPT-01 | F1 next event and session schedule | Done (docs/SPORTS.md) |
| SPT-02 | Local countdown, reminders, idle hide | Countdown and reminders done (docs/EVENTS.md); idle hide deferred P3 |
| SPT-03 | F1 results and driver/constructor standings | Done (docs/SPORTS.md) |
| SPT-04 | Football/teams, provider feasibility | Done (docs/SPORTS.md); no source for the Ukrainian league |
| EVT-02 | Local ICS and generic events | Done (docs/EVENTS.md) |
| EVT-03 | Optional Home Assistant integration | Done by the local API (docs/EVENTS.md) |
| SPT-05 | Other sports and expanded ESP32 views | Deferred P3 |

Earlier illustrative 0.6.2/0.6.3 targets are not scheduled versions.
Sequence and timing require a new owner decision after higher-priority work.

## Entry and acceptance gates (future)

- Resolve current stability work and establish measured baseline, including
  #57 continuation stack, heap/largest block, alert success age and timing.
- Verify provider rights and costs; use deterministic fixtures for changed
  schedule, sprint, cancellation, reschedule, no events, time zone/DST,
  clock unsynced, malformed/oversize/stale feed, offline and backoff.
- Prove disabled variants have no sports polling and existing rotation,
  config import/export, rollback and capability hiding remain compatible.
- Full exact-head CI for all supported variants, measure flash/static RAM,
  stack and heap on actual builds. Preserve 8192 B minimum app-slot reserve
  and 32768 B warning; no feature removal or relaxed floor to fit sports.
- Exact-BIN Ultra/SDC2 tests, slow/failed network, alert freshness and
  latency, real-alert preemption, concurrent enabled features, 24 h soak.
  Compare against the same baseline/settings; verify actual 240x240 layouts,
  long labels, stale states, and footer/frame. Stop if a gate regresses.
- No beta/stable publication or flashing as part of this docs-only PR.
