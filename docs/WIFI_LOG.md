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
| `restart` | 1 web page, 2 setup-mode retry, 3 rescue mode or the quiet restart after a crash | the panel restarts itself on purpose, written right before the restart |
| `seen` | channel, 0 = not seen | boot scan result for each saved network, in the saved order |
| `rssi` | signal without the minus sign, dBm | follows `seen` for a network that was seen |
| `join` | network number; 128 and more = setup-mode retry | a join attempt starts |
| `assoc` | channel | the panel joined the router, still without an IP address |
| `disc` | reason code | the connection failed or dropped. Within one attempt only a change of the reason is written |
| `fail` | number of disconnects in the attempt | the attempt ran out of time (30 s, 8 s for an unseen network) |
| `ip` | channel | the panel got its IP address: the panel is on the network |
| `ap` | channel | the setup hotspot started |
| `chan` | channel | the radio channel right before a setup-mode retry |
| `apclient` | 1 joined, 0 left | a phone or computer on the setup hotspot (retries wait while one is there) |
| `found` | number of networks, 255 = the scan failed | how many networks the boot scan heard in all. 0 with neighbours around means the radio heard nothing; a normal number without our router means the router was missing |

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
and the crash record (76..100); words 0..31 belong to the update hand-off
and are never touched. Word 42 is left free for
the setup-mode Wi-Fi fix. The journal is kept best-effort: a reset in the
middle of writing one event loses that event (or, with all 31 slots used,
puts it in place of the oldest one); the rest stays readable. The code is in `src/WifiLog.h` (format, host test
`tests/test_wifi_log.cpp`) and `src/Net.cpp` (where events are written).
