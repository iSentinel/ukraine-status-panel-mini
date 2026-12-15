# RC10 laboratory acceptance

Use the frozen ESP8266 Shelly candidate from source 30b44e7 and the
independently audited RC7 recovery image. A read-only preflight is not
installation authority. Reconcile the candidate digest, exact device
identity, settings export and available OTA resources immediately before
the one permitted attempt. Stop the baseline observer before OTA.
Keep independent official alert access, backup power and recovery access.
If the transfer result is ambiguous, read status; never automatically
repeat the upload or roll back.

After restart, compare private settings exports, confirm the exact RC10
identity and embedded web UI, then collect a 20-minute service log with
tools/observe_services.py --version 0.6.0-rc10 --variant esp8266.
Compare with the recorded RC7 baseline using:

    python3 tools/compare_service_profiles.py --variant esp8266 \
      --baseline rc7-services.jsonl --candidate rc10-services.jsonl

The report separates sampled allocation differences and post-trust
margins. It requires full observation coverage and a compact-profile
receipt, but does not count distinct requests, prove uninterrupted
service, or establish hardware PASS. A cached success is not a new
request. Record compact trust and HTTP 200 with a reported power state,
then verify actual schedule content independently.

Physically check the 240x240 screen with BTC/ETH/SOL, a selected long
ticker, SHIB and PEPE. Save the selected mask, check only selected coins
are displayed, verify price width, reload Web UI and verify persistence.
Use a legacy-compatible mask before a planned downgrade. Restore the
owner's original settings after the test. Verify weather, time,
independent alert delivery/clear/stale behavior, Wi-Fi reconnect and
recovery separately. Do not mark hardware complete from HTTP alone.
The separate 24-hour soak and hardware evidence review remain mandatory.

## Long-duration service evidence

The separate QA tool tools/service_soak.py can collect 289 read-only
status samples at five-minute intervals over 24 hours. It fails closed
on lost reads or mixed identity, retaining partial JSONL. Offline review
checks full duration, gaps, uptime, safe mode, ESP8266 Wi-Fi reserve,
reported power state and all four other HTTP codes. Currency and crypto
refreshes are estimated from age and uptime; power, weather and alert
HTTP values are sampled receipts, not independent requests.
OBSERVED_GATES_PASS is not hardware qualification or proof of alert
delivery, certificate security, physical display or absence of all
outages. Start after the short comparison and any disruptive settings
or physical checks; if settings are changed during the test, invalidate
the run. Record separate manual evidence before release.

### Interpreting one day of rate samples

A single collector observes all services. Start the clock on completion
of the first read, then poll at 300 s offsets up to 86400 s inclusive.
Do not launch a concurrent cryptocurrency observer. Use an unused file
for collection and a local copy for review.

    python3 tools/service_soak.py --variant esp8266 --host PANEL_HOST --output day.jsonl
    python3 tools/service_soak.py --variant esp8266 --review day.jsonl

| Feed | Nominal poll | Maximum age (exclusive) | Longest allowed observed gap |
| --- | ---: | ---: | ---: |
| Kraken | 300 s | 900 s | 900 s |
| Bank | 3600 s | 10800 s | 3930 s |

The bank gap budget includes one 300 s sampling interval and 30 s
of jitter. Age is time since a successful fetch on the cube, distinct
from the HTTP cache age of the upstream response. A zero-second age
can be a fresh response. Reject missing bodies, errors, stale samples
and ages beyond device uptime. Count a new observed response only when
uptime minus age advances by more than two seconds. The first receipt
can predate the observation window. Compute nearest-rank p50 and p95
over these distinct receipts. Do not substitute the sample count for
the number of independent service calls. Exit codes are 0 for observed
gates passed, 2 for incomplete and 1 for a collection or input error.

Each new sample includes the display initialization flag, connection
and clock sync flags, primary stack space, TLS skips, weather freshness
and two error-presence flags. These are diagnostic readings only.
Display initialization cannot confirm visible pixels. A clear alert
error flag means the feed reported no error, irrespective of the alert
state. Logs collected without these fields remain readable, but lack
the evidence required by the extended review. Never concatenate runs.

## Shelly Pro 3EM recovery

The owner reports the meter loses power during outages. Observe a
natural interruption or use a controlled fixture. Do not interrupt
mains power for this test. The five-feed soak does not sample Shelly.

1. With a valid reading, record the selected phase and reported state.
   If the meter was offline at boot, expect unknown and a waiting
   indication until a valid reading arrives.
2. With no new readings for 60 seconds, expect stale, a muted last
   reading and a no-response message. Distinguish this from a measured
   zero. Do not infer an outage from a network timeout alone.
3. With SvitloBot disabled, the next poll is due 15 seconds after the
   first failure, 60 seconds after the second and 300 seconds after
   subsequent failures. Allow for the request duration and scheduling
   around alert checks. These are poll intervals, not recovery deadlines.
4. After power and LAN access return, verify that a valid three-phase
   reading restores reported status, clears the error and resumes the
   15-second cadence without restarting the cube or changing settings.
   Record actual recovery time separately. Investigate repeated failed
   polls while the meter is independently confirmed online.
