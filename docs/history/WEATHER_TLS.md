# ESP8266 weather transport

## Evidence from dev11

The first 30 five-minute observations cover 8700 seconds. The 21
consecutive weather errors from 17:48 to 19:28 EET all showed HTTP 0,
zero handshake time, zero body bytes and 97–98 ms elapsed. Cached data
became stale at 18:18. The first later HTTP 200 was sampled at 19:33.
Counts refer to snapshots. The observer does not count individual requests.

The shared TLS skip counter increased by 104. The lowest reported heap was
6376 B, 1256 B above the Wi-Fi reserve. Lowest block was 4040 B and
minimum reported continuation stack was 612 B. These lows are not paired
with a specific weather request. A resource rejection after parsing the
certificates is plausible but dev11 cannot identify that stage.

At RX 4096, the unchanged ESP8266 gates require 29012 B before trust,
26964 B after trust and a 6400 B contiguous block at both points. An
earlier schedule observation measured a 4600 B drop for the same four
certificates. With that drop, post-trust admission would need 31564 B
before parsing. This is a model, not a weather measurement.

## Changes in dev13

Open-Meteo presented a YR1 chain through Root YR to ISRG Root X1 on
2026-12-13. The build host verified api.open-meteo.com with TLS 1.2 in
separate contexts using just the firmware X1 and the four original
anchors. ESP8266 weather now starts with that same X1. Only a transport
failure with BearSSL error 62 selects the other profile for the next
scheduled request. The full profile retains YE1, YE2, X2 and X1.
The selected profile survives successful polls. Failed transport clears
the session. No immediate retry is added. Hostname and clock validation,
heap and block checks, alert, schedule and update trust remain unchanged.
There is no change to ESP32 weather trust selection.

The miniWeatherTlsAdmission object in /api/status records the profile
used for the last attempt, stage, root count, free heap, largest block
and required thresholds independently of miniPowerTlsAdmission.
Pre-trust and post-trust failures report resource shortfalls. Trust-empty
indicates no anchors parsed. Admitted only means the gates passed.
Compare HTTP status, freshness and errors separately.

## Offline review

Run from the matching source checkout against a copy of one log.

```sh
python3 tools/service_soak.py --variant esp8266 --version 0.6.0-dev11 --review dev11-snapshot.jsonl
python3 tools/service_soak.py --variant esp8266 --version 0.6.0-dev13 --review dev13-snapshot.jsonl
```

The default remains RC10. Old logs have no weather admission evidence.
For dev13 the reviewer requires valid receipts and reports stage counts,
maximum observed deficits and the range of pre/post free-memory changes
by profile. System allocations can contribute to these changes. Exit 2
means incomplete or failed observation criteria. Exit 1 means invalid
input or a collection error. Exit 0 covers the observed gates only.

Check that weather stays fresh across at least two scheduled refreshes
before interpreting a full 289-sample day. Keep the 5120 B Wi-Fi reserve
and verify uptime continuity, no safe mode, all sources, screen migration
and hardware recovery separately. See the dev13 activation entry in ROADMAP.md for device results.
