# Second weather place: checks on a real panel

The second weather place adds one more request to the forecast server and
one more screen. Host tests and the build cannot show how that behaves on
a real panel. This page lists the checks to run on a panel, step by step,
so that anyone can repeat them and get comparable numbers.

**State of these checks: partly run on one SmallTV-Ultra, NOT RUN on
SDC2.** See the table at the end. A check that was not run stays
"NOT RUN"; it is never replaced by a guess or by a number from another
build.

Running them means installing a test build on a panel. That needs the
owner's permission for that panel; this page does not give it.

## What you need

* a panel in the home network and its address (`PANEL` below);
* the firmware file of this change for that board, built by CI or by
  `pio run -e <variant>` (see `docs/BUILD.md`), and the same build of the
  base branch for the comparison;
* a Linux computer the panel's traffic goes through, to slow the network
  down (`docs/LOAD_TIMING.md`, "What you need");
* Python 3.8+ with `pip install loguru requests`, and `curl`.

If a web password is set, add `--digest -u admin:PASSWORD` to every
`curl` line.

## Before every run: write down what is measured

1. The build variant (for example `usp_mini_release` for SmallTV-Ultra,
   `usp_mini_sdc2` for the SDC2 board).
2. The SHA-256 of the exact file that was installed:

   ```
   sha256sum firmware.bin
   ```

3. After the install, the version and variant the panel reports:

   ```
   curl -s http://PANEL/api/status | python3 -c "import json,sys; s=json.load(sys.stdin); print(s['version'], s['variant'])"
   ```

Numbers without these three lines are not evidence for this build.

## The numbers to read

All come from `http://PANEL/api/status`:

| Field | Meaning |
|---|---|
| `heap`, `maxblk` | free memory now and the largest free block, in bytes |
| `lowHeap`, `lowBlk` | the lowest of both since the panel started |
| `miniAlertLateMaxMs` | the most an alert check started late since the start, in ms |
| `miniAlertChecks` | alert checks started since the start |
| `miniWeather2Fresh`, `miniWeather2Error`, `miniWeather2Status`, `miniWeather2ElapsedMs` | the second place: fresh or not, the last error, HTTP code and request time |
| `miniWeather2Requests` | requests for the second place started since the panel started |
| `miniAlertGoodChecks`, `miniAlertGoodAgeSec` | alert checks with a valid answer since the start, and the age of the last one in seconds; a missing age means "not known" |
| `uptime` | seconds since the panel started; a smaller value than before means a restart |
| `miniWeatherFresh`, `miniWeatherError` | the main place, to see that it is not disturbed |

## Check 1. Baseline against the second place switched on

1. Install the build. Leave the second place empty. Turn on the screens
   the panel normally shows. Restart the panel (System → Reboot).
2. Run 31 minutes and keep the summary:

   ```
   python3 tools/panel_stress.py --host PANEL --output base.jsonl \
       --minutes 31 --pause 2 --burst 3 --qualify
   ```

   At the end read `heap`, `maxblk`, `lowHeap`, `lowBlk` once more.
3. On the Weather tab, card "City 2", choose a second place in another city than the main
   one, switch on "Weather, second place" on the Screens tab, save, and
   restart the panel.
4. Run step 2 again with `--output second.jsonl`.

Pass: `qualification.passed` is true in both runs; `miniWeather2Fresh` is
true and `miniWeather2Error` is empty during the second run;
`miniWeatherFresh` stays true; `alert_late_max_ms` of the second run is
not above the limit of `tools/panel_stress.py` (22 s). Write down the
difference of `lowHeap` and `lowBlk` between the two runs.

## Check 2. Slow and failing forecast server

1. Second place on, as after check 1. Slow network (`docs/LOAD_TIMING.md`,
   step 3: 300 ms delay), restart the panel, 31 minutes:

   ```
   python3 tools/panel_stress.py --host PANEL --output second-slow.jsonl \
       --minutes 31 --pause 2 --burst 3 --qualify
   ```

2. Bad network (`docs/LOAD_TIMING.md`, step 4: 800 ms delay, 3 % loss),
   restart the panel, run again with `--output second-bad.jsonl`.
3. No answer at all from the forecast server. On the computer the
   traffic goes through, drop only what this panel (`PANEL`) sends to the
   addresses of the forecast server. The main weather uses the same
   server, so it gets no answer either. Save this as `block.sh` and run it
   with `PANEL=192.0.2.10 bash block.sh`:

   ```
   #!/bin/bash
   # Blocks the forecast server for one panel for 20 minutes. All rules
   # live in a chain of their own with a name no other run has, so nothing
   # that was in the firewall before is touched, and the cleanup removes
   # only what this run really added, also after Ctrl+C or an error.
   set -eu
   CHAIN="USPW2_$$"                       # $$: number of this run
   CREATED=no
   LINKED=no
   # Each step is undone only if this run made it; one failed step does
   # not stop the others.
   cleanup() {
     if [ "$LINKED" = yes ]; then sudo iptables -D FORWARD -s "$PANEL" -j "$CHAIN" || true; fi
     if [ "$CREATED" = yes ]; then
       sudo iptables -F "$CHAIN" || true
       sudo iptables -X "$CHAIN" || true
     fi
   }
   trap cleanup EXIT
   # Fails, and changes nothing, when a chain of this name is left from
   # an earlier run: remove that one by hand first.
   sudo iptables -N "$CHAIN"
   CREATED=yes
   for a in $(dig +short A api.open-meteo.com | grep -E '^[0-9.]+$'); do
     sudo iptables -A "$CHAIN" -d "$a" -j DROP
   done
   sudo iptables -I FORWARD -s "$PANEL" -j "$CHAIN"
   LINKED=yes
   python3 tools/panel_stress.py --host "$PANEL" --output second-blocked.jsonl \
       --minutes 20 --pause 2 --burst 3
   # The rules of this run with their packet counts: keep this output.
   sudo iptables -L "$CHAIN" -v -n -x | tee "blocked-$CHAIN.txt"
   ```

   The saved list (`blocked-USPW2_….txt`) names the blocked addresses and
   how many packets each rule dropped. At least one count must be above
   0: only then was traffic really blocked. If all are 0 (the panel used
   another address of the server), the run does not count: restart the
   panel and run the script again. After the script,
   `sudo iptables -S | grep USPW2_` must print nothing.
4. Put the network back (`sudo tc qdisc del dev wlan0 root`).

Pass: no restart and no safe mode in any run; `alert_checks_on_time` is
true in every run and `miniAlertChecks` keeps growing while the forecast
server is blocked; `miniWeather2Requests` grows too (the panel keeps
trying, once a minute at most); while it is blocked `miniWeather2Error` is not empty,
`miniWeather2Fresh` is false and the screen of the second place says "no
data" or "stale", not an old temperature; a few minutes after the block
is removed `miniWeather2Fresh` is true again.

## Check 3. An alert comes first

`miniWeather2Requests` counts the requests for the second place that
started since the panel started. The time and the HTTP code of the last
request cannot show this: two requests in a row can have the same ones.

1. Before an alert of the chosen region (a real one: the test alert of
   the web page is only drawn and does not count) read
   `miniWeather2Requests` twice, 20 minutes apart: it grows.
2. When the alert begins (`miniAlert` says so), read the counter. Read it
   again every 5 minutes while the alert lasts, at least 20 minutes.
3. After the all-clear wait 20 minutes and read it once more.

Pass: the counter is the same in every read of step 2 (the first read is
made after the panel itself reports the alert, so a request that started
just before is already counted), and larger in step 3;
`miniAlertChecks` grows through all steps.

## Check 4. Switching the screen on and off many times

1. Second place set. Read `heap`, `maxblk` (the start values).
2. Switch the screen off and on 50 times, 5 seconds apart. `1027` is
   clock, weather and second weather; `3` is clock and weather. Use the
   numbers of your own screen set, with and without 1024:

   ```
   #!/bin/bash
   # Stops at the first write the panel does not accept or keep: an HTTP
   # error, no answer within 15 seconds, an answer other than
   # {"ok":true,...} or another value read back. A refused write would
   # otherwise look like a passed test.
   set -euo pipefail
   put() {
     curl -sS --fail --connect-timeout 5 --max-time 15 -X POST "http://$PANEL/api/config" \
          -H 'Content-Type: application/json' -d "{\"clock\":{\"miniScreens\":$1}}" |
       python3 -c "import json,sys; sys.exit(0 if json.load(sys.stdin).get('ok') is True else 1)"
     # Read the setting back: the panel must really keep the new screens.
     curl -sS --fail --connect-timeout 5 --max-time 15 "http://$PANEL/api/config" |
       python3 -c "import json,sys; sys.exit(0 if json.load(sys.stdin)['clock']['miniScreens']==$1 else 1)"
   }
   for i in $(seq 50); do
     put 3;    sleep 5
     put 1027; sleep 5
     echo "switch $i done"
   done
   ```

   Save it as `switch.sh` and run it with `PANEL=192.0.2.10 bash switch.sh`.
   The run counts only when it prints "switch 50 done".
3. Wait 2 minutes, read `heap`, `maxblk`, `lowBlk` again.

Pass (memory): no restart; `maxblk` at the end is not smaller than at the
start by more than 512 bytes; `miniWeather2Error` is never `no memory`;
the second place is fresh again a few minutes after the last switch.

### Check 4b. No more than one request a minute

Since one panel start, two requests for the second place must be at
least 60 seconds apart, also when its screen is switched off and on or
the place is changed. The 60 seconds are only the shortest gap: an
alert, a request with a higher priority or low memory can make the wait
longer. The time of the last request is not kept across a restart.

The panel reports a request counter, not the time of a request. So this
check reads the counter once a second and gives each time between two
requests as a range, "at least A, at most B seconds". It never rounds a
doubt up to a pass.

1. In a second terminal start the watcher, then run `switch.sh` of
   check 4 in the first one. The watcher only reads the status:

   ```
   python3 tools/weather2_rate_check.py --host "$PANEL" --output rate-switch.jsonl --minutes 12
   ```

2. Run the watcher again (a new `--output` name, `--minutes 35`) while
   changing the place instead of the screen: save two different second
   places in turn, 30 times, one a minute (card "City 2" on the Weather
   tab, or `weather2Location` in `/api/config`). Changes made only at
   the start are not enough: afterwards the panel asks once in 15
   minutes, and the watcher needs to see 3 requests.
3. Run both once more with the forecast server blocked (the script of
   check 2), so that every request for the second place fails.
4. Each run ends with a report; `python3 tools/weather2_rate_check.py
   --review rate-switch.jsonl` prints it again. Write down `verdict`,
   `requests_seen`, `shortest_gap_s` (the range), `longest_read_span_s`
   and the `alerts` part.

Pass (rate): every run says `"verdict": "PASS"`. That needs, within one
start of the panel: at least 3 requests seen; no two reads that cover
more than 10 seconds from the start of the first to the end of the
second (a slow read counts in full); a counter that only grows by 1;
every gap proven to be 60 seconds or more; in every read the alert
numbers, with `miniAlertGoodChecks` never going down and larger at the
end, `miniAlertLateMaxMs` not above 22000 and `miniAlertGoodAgeSec`
below 60. `NOT PROVEN` is not a pass: the report lists why, and the run
is repeated. A read without `miniAlertGoodAgeSec` is "not known"
(`reads_without_good_age`) and keeps the run from passing. A restart
also gives `NOT PROVEN`; the reads before and after it are judged apart.
So does a panel that did not answer for more than 10 seconds at the
start or the end of the run (`unread_at_ends_s`), and a negative or
broken number from the panel, which is treated as not sent.

## Check 5. A long run

Second place on, usual screens, normal network, 24 hours:

```
python3 tools/panel_soak.py --kind day --variant <variant> \
    --version <version> --host PANEL --output second-day.jsonl
```

Pass: exit code 0 (all gates of the "day" kind), and `lowBlk` at the end
is not below the value the same build shows without the second place by
more than 1 KB.

## Check 6. Settings

1. Before the update save the settings of the old firmware (System →
   Settings backup → Export settings). Install the new build: the old
   screen order and screens are kept, the row "Weather, second place" is
   right after "Weather" and switched off, the second place is empty.
2. Set a second place, save, restart: it is still there.
3. Export the settings, remove the second place, then bring the exported
   file back (Import & reboot): the second place is back.
4. Import the file of the old firmware: no second place, the old order.
5. Turn the panel off and on by its power: settings as in step 2 or 4.

## Results

| Check | SmallTV-Ultra (ESP8266) | SDC2 (ESP32) |
|---|---|---|
| Build variant, file SHA-256, reported version | Two runs, see below: `usp_mini_release` built from 6b832f0, and `usp_mini_release` of `main` beba093 | NOT RUN |
| 1. Baseline against second place | PASS on beba093 (second run below) | NOT RUN |
| 2. Slow and failing forecast server | NOT RUN | NOT RUN |
| 3. An alert comes first | NOT RUN (no real alert during the runs) | NOT RUN |
| 4. Switching on and off 50 times | Memory part PASS on beba093 (second run below). Check 4b (request rate) on 3f2fa2e (third and fourth run below): screen switching PASS, place changes PASS, failing forecast NOT RUN | NOT RUN |
| 5. A long run (24 hours) | NOT RUN | NOT RUN |
| 6. Settings | Steps 1-2 PASS; steps 3-5 NOT RUN | NOT RUN |

### SmallTV-Ultra run of 2026-12-16

These numbers belong to the image named in the table only. Later commits
of the branch (merges of the base branch) were not on the panel.

The image was installed through the panel's update page at 14:29 Kyiv
time; the panel was back in the network about 30 seconds later.

**Check 1: a comparison, not the check as written.** Two runs of
`tools/panel_stress.py --minutes 31 --pause 2 --burst 3 --qualify`; the
pass mark is the one this tool prints with `--qualify`. The revision of
the tool was not written down for each run; the raw logs and summaries
are kept privately by the owner. The check asks for the same image with
the second place off and then on. Here the first run was on the firmware
the panel had before (0.6.0 without this change, up for 16 minutes) and
the second run started right after a restart of the new image. So the two
columns show that nothing got visibly worse; they do not qualify the
image. Second place: Warsaw.

| Value | Baseline | With second place |
|---|---|---|
| `qualification.passed` | true | true |
| `miniAlertLateMaxMs`: the longest an alert check was overdue, ms (limit 22000). This is not the time one alert request took | 1577 | 1060 |
| Restarts, safe mode | 0, no | 0, no |
| `lowHeap`, bytes | 6688 | 7728 |
| `lowBlk`, bytes | 7192 | 6456 |
| `heap`, `maxblk` at the end, bytes | 31760, 26376 | 31712, 27864 |
| Lowest `maxblk` seen, bytes | 17760 | 18504 |
| Failed panel requests | 2 status, 1 notify | 1 status |
| Rounds with an alert source error | 11 | 3 |
| Weather errors | 0 | 0 |

Second place during the run (8 reads, 4.5 minutes apart): "not checked"
24 seconds after the restart, then fresh with no error at every read;
`miniWeather2Status` 200, `miniWeather2ElapsedMs` 1707-1729;
`miniWeather2Requests` 0, 1, 1, 1, 2, 2, 2, 3, which is one request per
15 minutes. The main weather stayed fresh; `miniAlertChecks` went from 1
to 201.

**Check 4: PARTIAL.** Screens 891 and 1915, 50 cycles, every write accepted and
read back. Before: uptime 2198 s, `heap` 31872, `maxblk` 21392. Two
minutes after: uptime 2865 s (no restart), `heap` 31904, `maxblk` 31536,
`lowBlk` 6456; second place fresh, `miniWeather2Error` empty. The error
field was not read during the switches, so a passing "no memory" in
between is not ruled out; that is why this check is not a full pass.

**Check 6: steps 1-2 only.** Step 1: after the update the screens stayed 891, the order
became `[0,1,10,3,5,6,7,4,8,9]`, the second place was empty and its
screen off. Step 2: Warsaw and screens 1915 were still there after a
restart. Steps 3-4 (export and import) and step 5 (power off and on)
were not run.

### SmallTV-Ultra run of 2026-12-16 on `main` beba093

Nothing was installed for this run. The panel reported version 0.6.0,
variant esp8266 and build `beba093`; it does not report the SHA-256 of
its image, so the file was not checked from the panel. Tools: `main`
beba093. 19:35 to 20:54 Kyiv time. Second place: Warsaw.

**Check 1: PASS.** The same image, second place off and then on. Each
run: settings saved, restart, `tools/panel_stress.py --minutes 31
--pause 2 --burst 3 --qualify` started at 58-59 s of uptime.

| Value | Second place off | Second place on |
|---|---|---|
| `qualification.passed` | true | true |
| Rounds | 704 | 725 |
| Restarts, safe mode | 0, no | 0, no |
| `miniAlertLateMaxMs`, ms (limit 22000) | 3361 | 3268 |
| `miniAlertChecks`, `miniAlertGoodChecks` at the end | 187, 176 | 187, 177 |
| `miniAlertGoodAgeSec` | 0-9 | 0-9 |
| Rounds with an alert source error | 21 | 18 |
| `lowHeap`, bytes | 5944 | 6936 |
| `lowBlk`, bytes | 5704 | 5720 |
| Lowest `heap`, lowest `maxblk` seen, bytes | 28440, 10952 | 28912, 11520 |
| `heap`, `maxblk` at the end, bytes | 32312, 30760 | 31832, 16672 |
| Failed status requests | 6 | 0 |

The main weather was fresh at every read in both runs. With the second
place on (8 reads, 4 minutes apart): fresh and no error every time,
`miniWeather2Status` 200, `miniWeather2ElapsedMs` 1701-1718,
`miniWeather2Requests` 1, 1, 1, 1, 2, 2, 2, 2. With it off the
`miniWeather2*` fields are absent. With it on, `maxblk` read 16672 from
the 4th minute on; with it off it moved between 20592 and 31208.

Every request of the web page failed in both runs with "reply exceeds
size budget": the page is larger than the limit in the tool. This is a
limit of the tool, not an answer of the panel, and the pass mark does
not depend on it.

**Check 4: memory part PASS.** 50 cycles, 100 writes accepted and read back, the
status read after every write. `miniWeather2Error` was "disabled" 50
times and "not checked" 50 times, never "no memory". Before: uptime
2005 s, `heap` 31832, `maxblk` 16672. Two minutes after: uptime 2674 s
(no restart), `heap` 32216, `maxblk` 16672, `lowBlk` 5720, second place
fresh.

Finding of this check: on this image every switch back on started a new
forecast request at once (`miniWeather2Requests` went from 3 to 52, one
request in about 12 seconds). The change after this image keeps the time
of the last request outside the state of the place, so a request for the
second place starts at most once a minute since one panel start. That
change, and check 4b that measures it, were not run on this image; they
were run later on 3f2fa2e, see the sections below.

### SmallTV-Ultra run of 2026-12-17, check 4b on 3f2fa2e

Nothing was installed for this run. The panel reported version
0.6.1-dev2, variant esp8266 and build `3f2fa2e`, which contains the
one-minute rule; it does not report the SHA-256 of its image. Tools:
`main` bb2f6cb. 08:11 to 08:36 Kyiv time. One more program read the
status of the panel once a minute during both runs (a log of the air
quality that only reads). Afterwards the settings were equal to the copy
saved before the runs.

| Value | Screen switched 50 times | Place changed 10 times |
|---|---|---|
| `verdict` | PASS | NOT PROVEN: only 2 requests seen, 3 needed |
| Writes accepted and read back | 100 of 100 | 10 of 10 |
| `requests_seen` (`miniWeather2Requests` before, after) | 3 (1, 4) | 2 (4, 6) |
| `shortest_gap_s`: at least, at most | 75.2, 80.5 | 63.4, 68.8 |
| Reads, usable reads | 637, 637 | 652, 652 |
| `longest_read_span_s`, `unread_at_ends_s` | 3.5, 0.0 | 2.7, 0.0 |
| Restarts (uptime before, after, s) | 0 (353, 1074) | 0 (1089, 1809) |
| `late_max_ms` (limit 22000) | 87 | 114 |
| `good_age_max_s` (limit 60), reads without it | 10, 0 | 10, 0 |
| `good_checks_grew`, `good_checks_went_down` | true, 0 | true, 0 |

Screen switching: on beba093 the same 50 switches started 49 requests;
here they started 3, each at least 75 seconds after the one before.

Place changes: the 10 changes started no burst of requests, and the one
gap seen was at least 63.4 seconds. That is not a pass. After the last
change the panel asks only every 15 minutes, so 12 minutes cannot show
3 requests. To repeat: watch for 35 minutes, or spread the place changes
over the whole run.

The place change run was repeated later the same day by the longer
procedure; see the next section. The 12 minute result above stays as it
was measured.

### SmallTV-Ultra run of 2026-12-17, check 4b place changes repeated

Nothing was installed. Same panel and build as above (0.6.1-dev2,
`3f2fa2e`). Tools: `main` 2230b71. 12:13 to 12:48 Kyiv time, a 35 minute
watch. Two second places were saved in turn 30 times, one a minute; all
30 writes were accepted and read back. Another read-only program read
the status of the panel during the run. Afterwards the settings were
equal to the copy saved before the run.

| Value | Place changed 30 times, one a minute |
|---|---|
| `verdict` | PASS |
| `requests_seen` (`miniWeather2Requests` before, after) | 28 (10, 38) |
| `shortest_gap_s`: at least, at most | 60.1, 68.7 |
| Reads, usable reads | 1842, 1842 |
| `longest_read_span_s`, `unread_at_ends_s` | 5.9, 0.0 |
| Restarts (uptime before, after, s) | 0 (8733, 10835) |
| `late_max_ms` (limit 22000) | 3695 |
| `good_age_max_s` (limit 60), reads without it | 12, 0 |
| `good_checks_grew`, `good_checks_went_down` | true, 0 |

The raw log and the report of the tool are kept privately by the owner.
SHA-256 of the raw log:
`2e77dc29435e3338806b1eb2d15107de78323f6f36b8939e30545aef9ac4db7e`; of
the report:
`58331f468a3530b50c5f2593a88bb4ec8f0f846cbf2a279304b803d29c621279`.

The run with a failing forecast server (step 3 of check 4b) is NOT RUN.

Still to do on the exact image of the release: checks 2, 3 and 5, steps
3-5 of check 6, check 4b (failing forecast; screen switching and place
changes again), and checks 1 and 4 again.
