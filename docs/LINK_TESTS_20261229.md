# Reproducing web and alert delays on Ultra and SDC2

The baseline is [5501a514](https://github.com/iSentinel/ukraine-status-panel-mini/commit/5501a514). It publishes the six 0.6.2-dev3 test images built at cfc34905. The host probes below exercise scheduling decisions with controlled inputs. They do not connect to a panel or identify the cause of an individual field outage.

## Start with the observation

Run [the LAN observer](USP-Mini-Web-Diagnostics-2026-12-29.md) once per pair of panels. Keep the same firmware variants, power supplies and router configuration while changing one factor at a time. Record the time of the failure and compare successive samples with the same uptime history. A reboot resets counters. The next successful status can contain evidence even if a sample timed out.

| What changed | What to inspect |
|---|---|
| Direct IP works but the name fails | Check the current DHCP lease and mDNS registration. |
| ESP32 reports a new completed loss | Compare the first and last reason, duration and time from the final association to the address. The counters track application attempts. They do not prove driver acceptance. |
| Fast TCP and late first byte | Compare queue delays, download time and alert lateness. Use the diagnostic Ultra build for loop maxima and connection ends. Other readers reset the loop maxima too. |
| A newer memory skip with no new good alert | Compare the skip's own free and largest block, RX and recovery time. The global TLS gate might already describe another service. |
| Only the tab that saved settings is stale | Check the outstanding request. Do not replay a write whose result is unknown. |

The observer keeps only known numeric fields for the extra evidence and a fixed set of skip stages. It omits ports and arbitrary text. Missing optional objects remain missing. Details of a pending ESP32 event, including the order of driver bits and callbacks, require separate instrumentation.

## Run the probes from the repository root

Use a host with Python 3.9+, a C++17 compiler and Node.js 18+. The existing station test also uses loguru.

```sh
python3 tests/test_usp_link_check.py
python3 tests/test_station_ready.py
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Itests/host_settings -Isrc tools/measure_alert_rx.cpp -o /tmp/usp-rx
/tmp/usp-rx
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tools/measure_join_timing.cpp -o /tmp/usp-join
/tmp/usp-join
git show v0.6.1:src/webui.html > /tmp/old.html
node tools/measure_wifi_save.cjs /tmp/old.html
```

A passing probe reproduces a baseline behavior. Change the expectations when testing a fix.

### Ultra alert buffer and the web queue

[NET-16 in #307](https://github.com/iSentinel/ukraine-status-panel-mini/issues/307#issuecomment-8181702964) injects one oversized TLS record result. It models a pending client costing 1,000 bytes at each retry and a fixed largest block. All sizes below are bytes after the client leaves. The observation window is 120 seconds.

| Free | Largest | Closed clients | Checks refused before trust |
|---:|---:|---:|---:|
| 30,000 | 20,000 | 9 | 9 |
| 33,000 | 9,000 | 9 | 9 |
| 31,500 | 20,000 | 1 | 0 |
| 33,000 | 20,000 | 0 | 0 |

The 31,500 case shows why freeing a waiting client can help. The first two show where it cannot help. Test bounded fallback after repeated local skips separately from a genuinely persistent need for a bigger record. Preserve TLS verification, Wi-Fi reserve, alert age rules and provider pauses.

### SDC2 association and DHCP

[NET-17 in #436](https://github.com/iSentinel/ukraine-status-panel-mini/issues/436#issuecomment-8181729933) supplies an association bit before the event callback reaches the application at the 10 s retry boundary. The real retry policy and modeled core disconnect the station once. With the live bit, or the callback delivered first, the model completes DHCP 100 ms later. Both controls and the clock wrap pass. Test the live bit and final readiness recheck on a real board with one and several networks.

### Both boards and an unresponsive tab

[NET-18 in #473](https://github.com/iSentinel/ukraine-status-panel-mini/issues/473) runs the page functions with two pending save responses. No status poll is scheduled after only one reply. Both v0.6.0 and v0.6.1 also reproduce this. Test serialization and finite response deadlines, keeping retries of ambiguous writes manual.

### Historical queue model

Download [the offline timing explorer](USP-Mini-Link-Study-2026-12-29.html) and open it locally. It preserves the [0cc3f778 experiment](https://github.com/iSentinel/ukraine-status-panel-mini/issues/307#issuecomment-8174875665) comparing the web handler delay across 576 synthetic configurations. Its AUTH_EXPIRE observation predates [#469](https://github.com/iSentinel/ukraine-status-panel-mini/pull/469), already included in dev3. Treat counts as boundary cases. The timing grid does not estimate failure frequency.
