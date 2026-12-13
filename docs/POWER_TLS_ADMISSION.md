# Power TLS admission diagnostics (RC7)

RC4 returned "trust or TLS heap" for schedule requests without a TLS
handshake. That message combines an empty trust-anchor list and a failed
post-trust resource check. The global TLS statistics can be overwritten
by a different request before the status endpoint is read.

RC7 stores a power-specific receipt of at most 32 bytes and streams it
through /api/status as miniPowerTlsAdmission. Stages are not-attempted,
pre-trust, trust-empty, post-trust, admitted. The pre/post free heap,
largest block, minimum required free heap and minimum block refer to the
same attempt. The ESP8266 root count is zero if not reached or unavailable;
ESP32 parses trust anchors during the TLS connection, so post fields
remain zero. Admitted means the resource gates passed, not that TLS,
certificate validation, HTTP or the schedule parser succeeded.

For rx=4096 on ESP8266 the existing pre-trust threshold is 29012 bytes;
post-trust is 26964 bytes; the largest-block threshold is 6400 bytes.
The Wi-Fi reserve remains 5120 bytes. No thresholds, trust anchors,
certificate checks, polling cadence or retry logic were relaxed.
Host fixtures exercise full-width readings and streamed JSON; hardware
measurements and target builds are still required.

RC4 live observations include repeated schedule failures, other successful
HTTPS requests and a planned hostname restart. Its continuous soak is
incomplete. Do not infer the exact failure cause from aggregate heap lows.

## Offline receipt review

tools/review_power_admission.py validates a single sanitized RC7 power
admission receipt against the actual target-specific resource thresholds.
It accepts a status JSON document on stdin or via --status. It is intentionally
not a network client and does not change settings or firmware.

Example for the ESP8266 Shelly variant, after a separately qualified update:

    curl --fail --silent --show-error --max-time 8 \
      http://panel.local/api/status | python3 tools/review_power_admission.py --variant esp8266

The report differentiates initial state, pre-trust resource failure,
empty anchor list, post-trust resource failure and resource admission.
It reports exact deficits in total heap and the largest block. It rejects
wrong identities, unsupported receive budgets, contradictory counters and
old firmware. ESP32 has no separate BearSSL post-trust phase.
The tool expects the four-anchor RC7 power trust profile; a changed
profile requires a revised validator. The output never includes SSID,
IP, credentials or other private settings.

A single receipt can be stale or repeated. No per-attempt sequence number
exists in RC7, so the tool explicitly leaves attempt_count null. Admission
does not establish HTTP, parsing, fresh schedule, uptime or soak success.
Use separate evidence for these criteria.

## Bounded laboratory observation

tools/observe_power_rc7.py captures a short, read-only JSONL session at
60-second intervals (1–30 minutes), or reviews that sanitized log.
Use only on a trusted LAN after the RC7 installation and initial identity
checks have been separately qualified. Example:

    python3 tools/observe_power_rc7.py --variant esp8266 \
      --host panel.local --duration 600 --output rc7-power.jsonl

    python3 tools/observe_power_rc7.py --variant esp8266 \
      --review rc7-power.jsonl

The observer stops on the first failed status read or identity mismatch.
It does not follow redirects, send configuration requests or retry failed
requests. A new output file is required. A report counts observations,
not unique requests; the current firmware has no attempt sequence ID.
Reported schedule state with HTTP 200 and no reported error is counted
separately from resource admission. This is a short diagnostic session,
not a 24-hour soak or complete physical qualification. Never interpret
the schedule as independently verified live mains power.

## RC8 compact trust optimization

RC7 measured 31384 B before trust allocation and 26784 B afterward, a
4600-byte decrease. The unchanged 26964 B post-trust requirement was missed
by 180 B. The largest block (20584 B) was sufficient.

RC8 uses the exact YE1 and ISRG Root X2 certificates already present in
kWeatherRoots, only for ESP8266 schedule requests. Other services and ESP32
continue using their previous trust lists. The compact profile removes
2047 B of DER payload; the actual heap saving must be measured on hardware.

A failed negative HTTP transport result with BearSSL NOT_TRUSTED (62)
selects the full existing profile for the next scheduled attempt.
There is no immediate retry. A failed full attempt selects compact again;
a successful full connection retains its profile for subsequent requests.
Any profile change clears the saved TLS session. HTTP 403/429 and ordinary
timeouts retain the original poll backoff. No insecure mode or weaker
certificate, time or hostname verification is introduced. The new profile
field in the admission receipt identifies the last attempt, not the next.
The RC8 status reviewer uses --version 0.6.0-rc8; the RC7 observer continues
to review its original version. RC8 target and live tests are outstanding.

### Explicit RC8/RC9 observation

The host-only QA observer retains its original filename for compatibility.
Select the exact installed version using --version 0.6.0-rc8 or
--version 0.6.0-rc9. The default remains RC7. Mixed firmware logs are
rejected. The trust_profiles summary shows the minimum and maximum
observed pre/post heap delta and signed post-trust margin per profile.
These are sampled resource measurements, not unique request counts or
proof of isolated allocator cost. Empty/unallocated trust receipts are
excluded. No profile or resource gate is changed by this observer.
