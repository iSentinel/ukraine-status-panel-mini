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
