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
3. No answer at all from the forecast server. On the computer the traffic
   goes through, drop what the panel sends to it (the address changes, so
   look it up first), restart the panel and watch 20 minutes:

   ```
   sudo iptables -I FORWARD -d "$(dig +short api.open-meteo.com | head -1)" -j DROP
   python3 tools/panel_stress.py --host PANEL --output second-blocked.jsonl \
       --minutes 20 --pause 2 --burst 3
   sudo iptables -D FORWARD -d "$(dig +short api.open-meteo.com | head -1)" -j DROP
   ```

4. Put the network back (`sudo tc qdisc del dev wlan0 root`).

Pass: no restart and no safe mode in any run; `alert_checks_on_time` is
true in every run and `miniAlertChecks` keeps growing while the forecast
server is blocked; while it is blocked `miniWeather2Error` is not empty,
`miniWeather2Fresh` is false and the screen of the second place says "no
data" or "stale", not an old temperature; a few minutes after the block
is removed `miniWeather2Fresh` is true again.

## Check 3. An alert comes first

During an alert of the chosen region (a real one, or wait for one: the
test alert of the web page does not count, it is only drawn) watch the
status for 15 minutes. Pass: `miniWeather2ElapsedMs` and
`miniWeather2Status` do not change during the alert (the second place is
not asked), and `miniAlertLateMaxMs` does not grow because of it.

## Check 4. Switching the screen on and off many times

1. Second place set. Read `heap`, `maxblk` (the start values).
2. Switch the screen off and on 50 times, 5 seconds apart. `1027` is
   clock, weather and second weather; `3` is clock and weather. Use the
   numbers of your own screen set, with and without 1024:

   ```
   for i in $(seq 50); do
     curl -s -X POST http://PANEL/api/config -H 'Content-Type: application/json' -d '{"clock":{"miniScreens":3}}' > /dev/null; sleep 5
     curl -s -X POST http://PANEL/api/config -H 'Content-Type: application/json' -d '{"clock":{"miniScreens":1027}}' > /dev/null; sleep 5
   done
   ```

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
