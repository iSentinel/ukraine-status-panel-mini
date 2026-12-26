# Wi-Fi event journal (`wifiLog`)

The panel keeps its last 31 Wi-Fi events in a small memory that survives a
restart. It was added for [issue 42](https://github.com/isentinel/ukraine-status-panel-mini/issues/42):
after a firmware update the Ultra sometimes stayed in setup mode for many
minutes, and without a serial cable nothing showed why. Now, once the panel
is back on the network, `/api/status` tells the story:

```
curl -s http://PANEL/api/status | python3 -c "import json,sys; print('\n'.join(json.load(sys.stdin)['wifiLog']))"
```

Only the ESP8266 builds (SmallTV Ultra) keep the journal. The ESP32 builds
have none and no `wifiLog` field: the NM-TV image has no flash to spare,
and on the ESP32 the Wi-Fi events run at the same time as the main loop,
which the journal (it has no lock) does not allow (`src/config.h`).

The journal only records. It changes nothing in how the panel joins Wi-Fi.
It is lost when the panel loses power, so do not unplug a panel whose
failure you want to read. No network names, addresses or passwords are kept.

## How to read a line

`b3 +12s disc 4` means: boot number 3 (counts 0..7 and starts again), 12
seconds after that start, a disconnect with reason code 4. Times stop at
65535 s (about 18 hours). To match a line with a router log, take the
panel's `uptime` from the same `/api/status` answer: the event happened
`uptime - 12` seconds before the answer (for the current boot only).

| Event | Value | Meaning |
|---|---|---|
| `boot` | reset reason code of the chip | the panel started. ESP8266: 0 power on, 1 hardware watchdog, 2 crash, 3 software watchdog, 4 software restart (update, settings, setup-mode retry), 6 reset button or power dip |
| `restart` | 1 web page, 2 setup-mode retry joined but too little memory to go on without a restart, 3 rescue mode or the quiet restart after a crash, 4 the router confirmed nothing for about 30 seconds and joining again did not work for 3 minutes, 5 setup-mode retry joined but the link was gone once the hotspot was off | the panel restarts itself on purpose, written right before the restart |
| `seen` | channel, 0 = not seen | boot scan result for each saved network, in the saved order |
| `rssi` | signal without the minus sign, dBm | follows `seen` for a network that was seen |
| `join` | network number; 128 and more = setup-mode retry | a join attempt starts; without a `disc` before it: the router confirmed nothing for about 30 seconds, so the panel joins again |
| `assoc` | channel | the panel joined the router, still without an IP address |
| `disc` | reason code | the connection failed or dropped. Within one attempt only a change of the reason is written |
| `fail` | number of disconnects in the attempt | the attempt ran out of time (30 s, 8 s for an unseen network) |
| `ip` | channel | the panel got its IP address: the panel is on the network |
| `ap` | channel | the setup hotspot started |
| `chan` | channel | the radio channel right before a setup-mode retry |
| `apclient` | 1 joined, 0 left | a phone or computer on the setup hotspot. Retries wait while a person uses the settings page there, and at most 5 minutes after the last use; a device that only sits on the hotspot does not stop them |
| `keep` | free memory in KB | a setup-mode try joined and the hotspot was turned off. Without a `restart` line right after it, the panel went on in normal mode without a restart. `restart 2` right after it: too little memory was free, so it restarted as before. `restart 5`: the link was gone once the hotspot was off. The value is read before mDNS starts, so the memory at the first alert check is a little lower |
| `found` | number of networks, 255 = the scan failed | how many networks the boot scan heard in all. A normal number without our router points to the router being missing or hidden at that moment. 0 is only a hint that the radio heard nothing: it can also mean a quiet place or a scan cut short, so compare it with the other boots |

Common reason codes: 2 authentication timed out, 4 association timed out
(no answer from the router), 15 key exchange timed out (often a wrong
password), 201 network not found, 202 authentication failed, 203 router
refused the association, 204 handshake timed out.

## Example

```
b1 +0s boot 4        update restart
b1 +2s found 14      the scan heard 14 networks
b1 +2s seen 3        the router is on channel 3
b1 +2s rssi 52
b1 +2s join 0
b1 +5s disc 4        no answer to the join request
b1 +32s fail 9       9 disconnects in 30 s
b1 +33s ap 1         setup hotspot on channel 1
b1 +125s chan 1
b1 +125s join 128    setup-mode retry of network 0
b1 +130s disc 15
```

A full journal adds about 900 bytes to the `/api/status` answer; it is
sent line by line, without extra memory.

## Where it is kept

ESP8266: RTC user words 43..75, between the quick restart counter (40..41)
(word 39 before it holds the reason of the last restart)
and the crash record (76..100); words 0..31 belong to the update hand-off
and are never touched. Word 42 is left free as a
spare word for later use.

The journal survives a restart. One failed join takes about 4 to 6 lines (`join`, one
`disc` for each new reason, `fail`), so the first failed join stays in
the 31 slots across a restart unless more than about 25 later events
push it out.

**Layout change and updates.** Builds before the journal moved (layout 1,
words 42..75) and builds after it (layout 2, words 43..75) do not read
each other's journal. After an update in either direction the panel sees
no valid journal and starts an empty one, so the events from before that
update are lost once. Layout 2 uses a new magic word that no stored event
can equal, so an old journal is never shown as garbage. Going back to a
layout 1 build overwrites the spare word 42 as well. The journal is kept best-effort: a reset in the
middle of writing one event loses that event (or, with all 31 slots used,
puts it in place of the oldest one); the rest stays readable. The code is in `src/WifiLog.h` (format, host test
`tests/test_wifi_log.cpp`) and `src/Net.cpp` (where events are written).

## Checking it on a panel

`tools/wifi_log_check.py` restarts a panel many times, by a firmware
update over Wi-Fi or by a plain restart. After each restart it notes how
many seconds the panel needed to answer again, the journal of that boot,
whether the last line from before the restart is still among the
entries of the earlier boots, whether setup mode was used, whether the
panel runs the expected build (its build id must be in the image sent, or
unchanged after a plain restart) and whether the crash record came
through unchanged. Each run is one JSON line in the output file
(`wifi_log_runs.jsonl` by default), and a short summary comes at the end.
The exit code is 1 when any check failed; a slow join alone is not a
failure, it is what the series measures.

```
pip install requests loguru
# 6 updates switching between two images, then 6 plain restarts
python tools/wifi_log_check.py --host 192.168.1.50 --yes \
    --image a.bin --image b.bin --flashes 6 --restarts 6
```

After an update from a layout 1 build the journal starts empty and then
holds only the events of the new boot: pass `--expect-reset` for that
series, and the first run then fails if any older entry is left. Run
`python tools/wifi_log_check.py --help` for every option.
