# Request times and alert checks under load

The panel does one network request at a time. While it waits for a slow
weather, power schedule or rates server, the next alert check waits too.
This page says how to measure how long these requests take and how late
the alert checks start, with every optional screen on and a slow network.

What the panel reports in `/api/status` (from 0.6.1 on):

| Field | Meaning |
|---|---|
| `miniAlertLateMaxMs` | the most an alert check started later than planned since the panel started, in ms |
| `miniAlertLateNowMs` | how late the next alert check is right now, in ms (0 while it is not due yet): shows a check that is still waiting |
| `miniAlertChecks` | how many alert checks started since the panel started: it grows while alerts are checked |
| `miniAlertGoodChecks` | how many alert checks got a valid answer (read and understood) since the panel started |
| `miniAlertGoodAgeSec` | seconds since the last valid alert answer. Left out while alerts are off or no valid answer came yet for the current alert place; a failed, broken or skipped check never makes it smaller. It stops at 2147483 (about 24.8 days) and stays there until a valid answer comes |
| `miniAlertElapsedMs`, `miniWeatherElapsedMs`, `miniPowerElapsedMs`, `miniCryptoMs`, `miniCurrencyMs` | how long the last request to that source took, in ms |
| `...HandshakeMs` | how much of it was the connection and the TLS handshake |

`miniAlertLateMaxMs` also grows while the panel has no Wi-Fi or no exact
time, because it does not check alerts then. Use runs where Wi-Fi stayed
connected; restart the panel before each run so the value starts at 0.

## What you need

* the panel in the home network and its address;
* a Linux computer that the panel's traffic goes through, for example a
  laptop that shares its connection as a Wi-Fi hotspot, to slow the
  network down (any router with a "delay" or "bad network" test mode
  works too);
* Python 3.8+ with `pip install loguru requests`.

## Steps

1. In the panel's web page turn on every optional screen the build has:
   weather, power schedule, voltage, bank rates, crypto rates, SvitloBot,
   fuel prices, air quality. Save, then restart the panel (System →
   Reboot).
2. Normal network first, 31 minutes (a qualification needs 30 full
   minutes between the first and the last round):

   ```
   python3 tools/panel_stress.py --host PANEL_IP --output normal.jsonl \
       --minutes 31 --pause 2 --burst 3 --qualify
   ```

3. Slow network. On the hotspot computer find the Wi-Fi interface that the
   panel is connected to (`ip link`, for example `wlan0`) and add a delay
   of 300 ms with a spread of 100 ms to everything sent to the panel:

   ```
   sudo tc qdisc add dev wlan0 root netem delay 300ms 100ms
   ```

   Restart the panel and run step 2 again with `--output slow.jsonl`.
4. Bad network: change the delay to 800 ms and lose 3 % of the packets:

   ```
   sudo tc qdisc change dev wlan0 root netem delay 800ms 200ms loss 3%
   ```

   Restart the panel and run step 2 again with `--output bad.jsonl`.
5. Put the network back to normal:

   ```
   sudo tc qdisc del dev wlan0 root
   ```

6. For each log keep the summary:
   `python3 tools/panel_stress.py --review slow.jsonl --qualify`. Write down the
   board, the build, the firmware version and the network settings next
   to it.

## Reading the summary

* `slowest` holds the longest time of each source seen during the run and
  `miniAlertLateMaxMs`.
* `alert_late_max_ms` is the most an alert check was late, counting both
  checks that ended and a check still waiting at a sample.
* `alert_checks_on_time` is false when that is more than
  `ALERT_LATE_LIMIT_MS` (22 s, see `tools/panel_stress.py`); the run then
  does not pass. It is null when a sample lacks one of these numbers or
  has a broken one (not a whole number from 0 to 4294967295), for example
  with firmware before 0.6.1: that is no evidence, not a pass. With
  `--strict-timing` (part of `--qualify`), a missing number in any sample
  fails the run.
* `restarts` and `safe_mode_seen` must stay 0 and false.
* With `--qualify`, which these steps use, `qualification` lists the checks
  of a complete run: the stress test itself passed (no restart, no safe
  mode, alerts working at the end), the run clock is usable (every round
  has its time since the start by a clock that never jumps, `mono`, and
  the rounds are numbered without a gap), at least 30 minutes by that
  clock, a status answer in every round, no more than 30 s between
  rounds, the alert check count was valid in every answer, never went
  down and grew, every answer sent the alert error as text (`""` when
  none), and both alert check times are valid and on time. From pass
  rules version 3 two more checks follow (issue #86):
  * `alert_answers_grew`: the count of valid alert answers
    (`miniAlertGoodChecks`) was valid in every answer, never went down
    and grew;
  * `alert_answers_fresh`: in every sample the last valid alert answer
    was younger than 60 s (`miniAlertGoodAgeSec`, the same limit as in
    `tools/weather2_rate_check.py`). Checks that start on time but fail,
    for example with "TLS heap after trust", make the age grow, so such a
    run does not qualify even when it recovers before the end. A missing
    or broken age fails too (alerts off, or an answer of a burst without
    it). Only right after a restart, while the panel has no valid answer
    yet (`miniAlertGoodChecks` 0) and runs less than 180 s
    (`FIRST_ANSWER_SECONDS`), may the age be missing. Each answer of a
    burst is judged on its own before the burst is joined (`alert_fresh`
    in the log), so the joined numbers of two answers cannot hide a
    stale one or fail two good ones.

  The age is read only at the samples, every round. A shorter gap between
  two samples can stay unseen. Only a run
  with `"passed": true` there counts as a timing qualification; a shorter
  or broken run is at most a test of the tool. Logs made before `mono`
  was kept cannot qualify.
* While the panel waits for one of its own requests (up to 16 s: 10 s
  for the connection and the TLS handshake, 6 s for the answer) it
  serves no web page. A request to the panel that arrives then waits.
  From pass rules version 2 (`CRITERIA_VERSION` in
  `tools/panel_stress.py`, written to every log row and to
  `criteria_versions` in the summary) the test waits for that:
  * each single wait of the network library (connecting, the headers,
    the next piece of the body) may take up to 20 s (`TIMEOUT`);
  * the whole request has a time budget of 24 s (`REQUEST_SECONDS`).
    It is a checked budget, not a hard deadline: the time is checked when
    the headers come and after every piece of the body, and the network
    library can wait several times between two checks. A request past the
    budget counts as failed, with its real time.

  So such a request counts as slow, not as lost; `slow` under
  `requests` in the summary counts answers slower than 4 s. A browser
  waits much longer. The reason of every failed request, the status
  included, is kept in the log under `why`. A run qualifies only after
  it was made with the current pass rules; a log of version 1 keeps its
  old verdict.
* A restart is found by comparing the panel's uptime with the test's own
  clock: each answer tells a window of time in which the panel started
  (`boot` in the log). When the windows of one burst share nothing, or a
  window shares nothing with the time shared by all windows since the
  last restart, the panel restarted. A qualification needs a valid window
  from every answer (`boot_evidence_complete`). Logs of version 1 have no
  windows; there only an uptime that goes down counts.
* `miniAlertChecks` counts alert checks that **started**, not answers that
  worked. Whether the alert source answered is shown by `alert_ok` and
  `alert_source_errors`. The panel also sends `miniAlertGoodChecks` and
  `miniAlertGoodAgeSec` (see the table above). The summary shows how many
  checks started (`alert_checks_started`) and how many got a valid answer
  (`alert_answers_good`) during the run, and the oldest the last valid
  answer was at a sample (`alert_good_age_max_s`). A count is null when
  it went down (a restart) or fewer than two samples have it.
* Each round asks the status several times at once (`--burst`). The log
  keeps, from all these answers, the largest valid timing numbers, the
  smallest free memory and uptime, safe mode or a source error when any
  answer shows it, and two flags: `alert_times_complete` (false when an
  answer lacked an alert check time or had a broken one) and
  `alert_checks_complete` (the same for `miniAlertChecks`, needed only by
  `--qualify`). The other times, such as those of the power schedule, are
  only shown: a build without the power schedule never sends them.

A run on a real panel is the only evidence for this check. Host tests show
only that the tool counts correctly.
