# Ultra ESP8266 Wi-Fi recovery and alert checks

[Tracking issue #436](https://github.com/iSentinel/ukraine-status-panel-mini/issues/436) · 27 December 2026 ·
[Code reviewed at 056982ae](https://github.com/iSentinel/ukraine-status-panel-mini/commit/056982aee8d67df64366971a28da2cff634a5dd545731970ed2c474d44118351)

Start with **WIFI-01**. A repeatable local load prevented the panel from
sending alert requests. A smaller queue is easy to compare against the
current build. In parallel, test delayed DHCP (**WIFI-02**) and collect
traces of partial outages (**WIFI-03A**). Keep automatic recovery for
partial outages off until the traces can distinguish the causes
(WIFI-03B tells what came of it).

The [28 December follow-up](WIFI_LOADER_REVIEW_20261228.md) adds host
reproductions, a controlled reconnect experiment and checks for Wi-Fi
handover from the factory firmware on Ultra and SDC2.

## What the measurements show

The observations below come from the linked Ultra runs. They describe
earlier builds. Each proposed change needs a matched test on its own build.

| Observation | Evidence and interpretation |
| --- | --- |
| Alert request never sent | [#307, 8b832e8](https://github.com/iSentinel/ukraine-status-panel-mini/issues/307#issuecomment-8128327320) recorded 30 pre-trust memory refusals with four waiting connections in five 40 s windows. With one connection in two windows and none in five windows there were zero. Free heap fell from about 31 KB to 21–23 KB. The run predates [#429](https://github.com/iSentinel/ukraine-status-panel-mini/pull/429). Repeat on the current baseline. |
| Still associated, requests time out | [#431, 8b832e8](https://github.com/iSentinel/ukraine-status-panel-mini/issues/431#issuecomment-8121768062) lost 14 of 18 large pings (1,400 bytes) and 0 of 48 short pings during one burst. Three consecutive alert checks failed to finish the handshake. A short ping or a live MQTT session alone cannot establish link health. |
| Large packets lost on the way to the panel | A [directional test](https://github.com/iSentinel/ukraine-status-panel-mini/issues/431#issuecomment-8122986617) lost 31 of 72 large UDP probes with a short reply. The [two-panel test](https://github.com/iSentinel/ukraine-status-panel-mini/issues/431#issuecomment-8128327534) also saw a burst on the second Ultra. Switching to 802.11g did not prevent a burst. The cause remains open. |
| Watchdog reset | [#333](https://github.com/iSentinel/ukraine-status-panel-mini/issues/333#issuecomment-8124014697) recorded the same `lmacProcessTxSuccess` stop twice. Record the reset reason and matching ELF separately. Packet loss alone does not explain this stop. |
| Setup mode recovered a connection | In [#393](https://github.com/iSentinel/ukraine-status-panel-mini/issues/393#issuecomment-8092166430), retaining the join without restarting cost 26 out of 335 alert checks in one hour. Keep the existing restart after a successful setup retry. |

## P0 · Protect alert checks

### WIFI-01 · Limit waiting web connections

[WebPortal.cpp](../src/WebPortal.cpp) calls `server.begin()`. In ESP8266
Arduino Core 3.1.2 the [web server](https://github.com/esp8266/Arduino/blob/3.1.2/libraries/ESP8266WebServer/src/ESP8266WebServer-impl.h)
starts [WiFiServer](https://github.com/esp8266/Arduino/blob/3.1.2/libraries/ESP8266WiFi/src/WiFiServer.cpp)
with a default limit of five pending clients. A client already accepted by
the portal is outside that queue.

1. Compare the default with two pending clients, then one. Use the
   ESP8266 listener's `begin(port, backlog)` at startup. Preserve the
   wrapper's close/reset behavior and verify that the selected lwIP build
   enforces the limit. Leave ESP32 and the loader alone.
2. Check `PortalServer::readRound()` with queued clients both with and
   without request data. In this core `hasMaxPendingClients()` compares
   against the compile-time default even after a smaller runtime limit.
   Check the short wait path explicitly. Trial shorter idle and incomplete
   request timeouts separately so their effects can be measured.
3. Repeat the matched windows from #307 on the test panel. Also repeat
   the three-reader test for 10 minutes plus 3 minutes of recovery. Keep
   the polling schedule, MQTT state and optional sources equal within
   each comparison. Include cold start, parallel browser requests, saves,
   a slow upload and a complete OTA check on the test unit.

Choose the largest limit that gives zero local memory refusals and keeps
the portal usable. Reject a change that breaks normal browsing, settings
or updates. Keep [TlsGate.h](../src/TlsGate.h) and the 5,120 B
[Wi-Fi reserve](../src/WifiReserve.h) intact.

### WIFI-02 · Give DHCP time during normal operation

[Net.cpp](../src/Net.cpp) enables automatic reconnect in station mode.
While disconnected, `netLoop()` can ask for a reconnect after 10 s and
rotate saved networks after 45 s on a retry tick. It does not consult
`g_assoc` there. Boot and setup already have a one-time DHCP extension
in [MiniWifiRetryPolicy.h](../src/MiniWifiRetryPolicy.h). An interrupted
lease negotiation is a hypothesis to test for [#42](https://github.com/iSentinel/ukraine-status-panel-mini/issues/42).

- Track association, address acquisition and loss separately. Trial one
  30 s grace period from association before a forced reconnect or rotation.
  Duplicate events must never extend the same attempt indefinitely.
- Let the driver try first. Trial manual retries after 5, 10, 20 and then
  30 s when unassociated. Reset on a valid IP. Keep a bounded path to the
  next saved network. Avoid blocking scans in the display loop.
- Extend [retry tests](../tests/test_wifi_retry_policy.cpp) for a lease
  just before and just after the deadline, missing DHCP, AP restart,
  disassociation during grace, multiple networks and `millis()` wrap.
  Measure time to the first valid alert response as well as time to IP.

### WIFI-03A · Observe partial outages

Keep the [keep-alive guard](../src/KeepAliveGuard.h) and the existing
[dead-link recovery](../src/DeadLinkRecovery.h) independent. The latter
already retries and has a three-minute restart deadline. Partial failures
must never start or extend that deadline.

| Proposed state | Evidence or action |
| --- | --- |
| HEALTHY | Recent valid responses. Clear the failure streak. |
| SUSPECT | An attempted transport request timed out. Record the phase, age and source. |
| DEGRADED | Repeated timeouts across independent paths, for example two unfinished alert handshakes plus a failing local request in the same window. Record when a rejoin would have been considered. |
| RECOVERING | In 03B only, wait for an address and fresh valid responses after one permitted rejoin. |
| COOLDOWN | Suppress further partial-outage actions for a bounded interval. Keep observing and checking alerts. |

Start with existing requests. Exclude local memory refusals, deferred tasks, invalid
payloads and HTTP errors. A single failing service cannot trigger a rejoin.
Use a working LAN with broken DNS or a disconnected WAN as negative
controls. Without independent evidence, keep observing. Replay event
traces on the host and count false positives before enabling any action.

### WIFI-03B · Test a single rejoin after reviewing 03A

Only in an opt-in build, let one recovery path act at a time. Suppress
the trial during OTA, settings writes, setup, DHCP and dead-link recovery.
Set a finite recovery deadline and cooldown before the trial. Require a
fresh healthy interval before rearming. Do not add a reboot path. Compare
time to the next valid alert with passive recovery. Revert to observation
if the trial lengthens an outage, interrupts a healthy service or loops.
Cover overlaps and timer wrap in [recovery tests](../tests/test_dead_link_recovery.cpp).

**Built after the trial of 28 December, changed on 31 December.** In four
bad times on one Ultra the loss ended at once after a new join (twice) and
went on for 290 s and 428 s without one (twice). So 0.6.2 joined again after
two unanswered alert checks in a row. A larger test did not confirm that it
helps. In the night of 31 December one Ultra took turns in 40 bad times,
20 with a join and 20 without:

| | Join | Nothing |
| --- | --- | --- |
| Until the loss ended, average / middle / longest | 17 / 7 / 92 s | 11 / 7 / 30 s |
| Loss came back within 5 minutes | 10 of 20 | 15 of 20 |
| Answered alert checks in the next 5 minutes, per case | 23.9 | 22.9 |

None of these differences is larger than chance can explain. But in the
same night four new joins on two panels failed at first and took 24, 57, 79
and 133 s. So the Ultra now joins again only as a last resort, **after 10 minutes
without any answer to an alert check**:

- Not within 5 minutes of any other join, also after a change of the alert
  region, and not while the dead-link recovery runs. It never starts or
  extends the three-minute restart deadline.
- Not without an address, in setup mode, while the web page takes in a
  large body or new firmware, or with a restart on its way. Settings are
  saved and uploads are taken in one go, never in the middle of an alert
  check.
- After a join a check has to be answered before the next one.

**The alert checks alone decide**, unlike planned above. Waiting for a
second failing service would have been too late: in the bad times most of
the unanswered requests were alert checks. For a region with two servers
([ALERT_SOURCES.md](ALERT_SOURCES.md)) both have to stay silent, and an
answer from either one starts the count again. So an outage of one costs no
join, also when checks of the other one were not sent for lack of memory. The city of Kyiv and the few districts without
a second server have only one: there the panel cannot tell a bad connection
from a server that is down, and such an outage costs one join, about
2 seconds without Wi-Fi, however long it is.
`miniLink` in [`/api/status`](LOCAL_API.md) counts the joins.

## P1 · Compare one change at a time

### WIFI-04 · Transmit power

[Platform.h](../src/Platform.h) requests 802.11n, 20.5 dBm and
`WIFI_NONE_SLEEP` before joining. Keep those defaults. Compare requested
power settings of 20.5, 17.5, 15 and 13 dBm on two Ultras, swapping which
unit runs the candidate in the second interval. Hold PHY mode, position,
power supply, AP channel, polling and optional sources constant. Log
short and 1,400-byte loss, retries, RSSI, handshake times and alert gaps.
Repeat across several bursts. A change in panel transmit power may have
little effect on packets travelling from the AP to the panel.

### WIFI-05 · Try the last working channel at boot

Trial a 3–5 s association attempt using a validated channel and BSSID hint
from RTC memory. If it associates, allow DHCP to finish. On a miss, fall
back once to the existing boot scan (about 2 s), saved network order and
normal budgets (30 s for a visible or sole network, 8 s for other unseen
networks, one 30 s DHCP extension). Keep the mesh workaround for refusal
203 and setup recovery. Test a changed channel, a replaced AP, hidden
SSID, stale hint, reset and cold start. Compare the slowest boots too.

Verify the [RTC layout](../src/Platform.cpp) before reserving words.
Protect the OTA hand-off, restart information, [journal](WIFI_LOG.md)
and [crash record](../src/CrashRecord.h). Invalidate hints on settings
changes. Keep credentials out of the cache and BSSIDs out of diagnostics.

### WIFI-06 · Defer optional requests without starving them

In [MiniClient.cpp](../src/MiniClient.cpp), preserve the next alert
deadline and allow MQTT maintenance only when memory permits. During
degradation, space out optional requests and keep the last values with
their ages. Resume one eligible source at a time, oldest due first,
respecting grouped schedule requests and each source's retry policy.
Check both weather locations, outages, rates, AIDA64, Shelly and MQTT
through 24 h and 72 h active and stale alerts, midnight and recovery
([#290](https://github.com/iSentinel/ukraine-status-panel-mini/issues/290)). Record deferral separately from failure.

## P2 · Diagnostics

### WIFI-07 · Show Wi-Fi diagnostics

Add a small Wi-Fi diagnostics view to the settings page. Reuse the
[31-event journal](WIFI_LOG.md) and [status fields](LOCAL_API.md).
Show state, channel, RSSI, time to IP, reason for the last disconnect,
rejoins, suppressed actions, timeouts and local memory refusals. Use
fixed-size counters, bounded text and existing polling. Avoid a second
history buffer. The journal wraps and its per-boot seconds stop at
65,535, so keep timestamps on the external test host for long runs.

## How to decide whether a change helped

Use separate commits and comparable runs. Code review can proceed with
host evidence. Mark device checks as pending until a panel has run the
exact image. Keep the [release checks in #83](https://github.com/iSentinel/ukraine-status-panel-mini/issues/83).

| Record for each 24–72 h comparison | Decision |
| --- | --- |
| Commit, image SHA-256, profile, core, tool revision, unit label, start and end times, uptime and enabled features | Compare the same conditions on reference and candidate. Split counters at restarts. Flag missing observations. |
| Changes in `miniAlertChecks` and `miniAlertGoodChecks`, longest failure streak, `miniAlertGoodAgeSec`, lateness and skip reasons | Aim for zero missed alert deadlines and zero memory skips. Separate induced network outages from local failures. Count actual checks, never status samples. |
| Loss by packet size, time from association to IP and from IP to a valid alert, worst and typical recovery times | Require repeatable improvement without extra disconnects or a longer alert gap. Report each control separately. |
| Flash, static RAM, minimum free heap, largest block over time, minimum continuation stack and resets | Target at most 256 B of added static RAM overall. Retain CI budgets and the proposed 900 B stack minimum in #83. Require zero watchdogs, unplanned restarts and unexpected setup or rescue entries. |
| Browser, save, OTA and optional feed results | Reject regressions. Restore the previous setting or disable the individual trial and repeat the failing case against the reference. |

Use [load timing](LOAD_TIMING.md) for the existing measurements.
`miniAlertSkip` describes the last skip only. For totals, use a dedicated
counter or a complete event trace. Report unknown totals as unknown.
