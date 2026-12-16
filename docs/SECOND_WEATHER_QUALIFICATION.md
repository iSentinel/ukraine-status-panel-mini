# Second weather place: checks on a real panel

The second weather place adds one more request to the forecast server and
one more screen. Host tests and the build cannot show how that behaves on
a real panel. This page lists the checks to run on a panel, step by step,
so that anyone can repeat them and get comparable numbers.

**State of these checks: NOT RUN on any device.** Fill in the table at the
end after a run. A check that was not run stays "NOT RUN"; it is never
replaced by a guess or by a number from another build.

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
3. On the Place tab choose a second place in another city than the main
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

Pass: no restart; `maxblk` at the end is not smaller than at the start by
more than 512 bytes; `miniWeather2Error` is never `no memory`; the second
place is fresh again a few minutes after the last switch.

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
| Build variant, file SHA-256, reported version | NOT RUN | NOT RUN |
| 1. Baseline against second place | NOT RUN | NOT RUN |
| 2. Slow and failing forecast server | NOT RUN | NOT RUN |
| 3. An alert comes first | NOT RUN | NOT RUN |
| 4. Switching on and off 50 times | NOT RUN | NOT RUN |
| 5. A long run (24 hours) | NOT RUN | NOT RUN |
| 6. Settings | NOT RUN | NOT RUN |
