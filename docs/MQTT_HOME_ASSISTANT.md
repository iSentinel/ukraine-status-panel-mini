# MQTT and Home Assistant

The panel can report its own state to an MQTT broker in the home network,
for example the Mosquitto add-on of Home Assistant. Home Assistant then
shows the panel as a device with a few sensors. The report is **off** until
you turn it on, and the panel works the same without it.

This is the first step of the [proposal](proposals/MQTT_HOME_ASSISTANT_PROPOSAL.md):
the panel **sends** its state. It can also **show values** sent to one
MQTT topic of your choice on the "Home server" screen (issue 108, see
[Values on the Home server screen](#values-on-the-home-server-screen)),
and short messages sent to the same topic
([Short messages](#short-messages-on-the-whole-screen)).
With **commands** switched on (off by default), Home Assistant can also
set the brightness, show a screen and send a short message
([Commands from Home Assistant](#commands-from-home-assistant)). Nothing
else: never a restart, an update or a settings change.

## Turning it on

Web page -> **MQTT** tab:

| Field | Meaning |
|---|---|
| Send the panel state to the broker | the main switch |
| Broker address | IPv4 address of the broker, for example `192.168.1.10`. A name such as `homeassistant.local` is not taken: looking a name up can wait longer than an alert check allows. Reserve a fixed address for the broker in the router |
| Port | `1883` unless your broker uses another one |
| User name, Password | the broker account for the panel. The password is stored on the panel and is never shown again; an empty field keeps the stored one |
| Topic | where the panel publishes. Empty means the automatic topic `usp-mini/<model>-<last 6 characters of the Wi-Fi MAC>`, for example `usp-mini/ultra-4d5e6f` |
| Add the panel to Home Assistant by itself | sends Home Assistant "MQTT discovery" messages (on by default) |
| Topic for the Home server screen | one exact topic with values for the "Home server" screen; empty (the default) means none. Ultra and Pro builds only, see below |
| Take commands from Home Assistant | listen to `<topic>/set` for the three commands below; off by default. Ultra and Pro builds only |

The Status tab (**Details** in the card "Device") then shows a line **MQTT**:
`waiting`, `connecting` or `online`, and the reason when the broker cannot be reached.

The connection is plain TCP, **not encrypted**: use only a broker in your
home network, and give the panel a broker user of its own.

## What the panel publishes

| Topic | Message | Retained |
|---|---|---|
| `<topic>/availability` | `online` after connecting; `offline` when the report is switched off, and by the broker itself (last will) when the panel vanishes | yes |
| `<topic>/state` | JSON, once a minute (below) | no |
| `homeassistant/sensor/<panel id>/<key>/config` | discovery message of one sensor, after every connection | yes |
| `homeassistant/number/<panel id>/brightness/config`, `homeassistant/select/<panel id>/screen/config`, `homeassistant/notify/<panel id>/notice/config` | discovery messages of the three controls, only with commands on (an empty message removes them when commands are off) | yes |

The panel id is `usp_<model>_<12 characters of the Wi-Fi MAC>`, for example
`usp_ultra_0200004d5e6f`. It does not change when the panel is renamed.

State message:

```json
{"alert":"clear","rssi":-52,"heap":29000,"uptime":86400,"alert_late_ms":120,"brightness":60,"fw":"0.6.1"}
```

| Key | Sensor in Home Assistant | Meaning |
|---|---|---|
| `alert` | Air raid alert | `clear`, `active`, `stale-active` (an alert whose source stopped answering), `unknown`, or `off` when alerts are switched off on the panel |
| `rssi` | Wi-Fi signal | dBm |
| `heap` | Free memory | bytes |
| `uptime` | Uptime | seconds since the panel started |
| `alert_late_ms` | Longest alert check delay | the longest an alert check started late since the panel started, in milliseconds |
| `brightness` | Brightness (control) | backlight level asked for, 0 to 100 %: from Home Assistant when it sent one, otherwise the saved one |
| `fw` | (device card) | firmware version |

The alert sensor repeats what the panel shows. It is **not** an official
warning channel: do not build safety automations on it alone.

With discovery switched off, the panel removes its discovery messages at
the next connection, and Home Assistant removes the sensors. Switching the
whole report off leaves the device in Home Assistant as "unavailable":
switch discovery off first and save, or delete the device in Home
Assistant.

## Mosquitto access list example

One broker user per panel, allowed to write only its own topics:

```text
user usp_livingroom
topic write usp-mini/ultra-4d5e6f/availability
topic write usp-mini/ultra-4d5e6f/state
topic write homeassistant/sensor/usp_ultra_0200004d5e6f/+/config
topic write homeassistant/number/usp_ultra_0200004d5e6f/+/config
topic write homeassistant/select/usp_ultra_0200004d5e6f/+/config
topic write homeassistant/notify/usp_ultra_0200004d5e6f/+/config
```

The last three lines are for the controls of the commands (Ultra and
Pro builds). Keep them also while commands are off: after every
connection the panel sends an empty message there, which removes
controls announced earlier from Home Assistant.

With commands on, the panel also reads its command topic. Only Home
Assistant may write to that topic, so nobody else on the network can
command the panel:

```text
user usp_livingroom
topic read usp-mini/ultra-4d5e6f/set

user homeassistant
topic write usp-mini/ultra-4d5e6f/set
```

The panel must not be allowed to write `<topic>/set` itself, and no other
user should be. When the broker refuses the subscription, the panel stays
online and the Status tab shows `MQTT commands: refused`. The controls
are announced before that answer comes, so they stay visible in Home
Assistant but do nothing: allow the subscription, or switch commands off.

Mosquitto itself does not answer that way (checked on the Ultra with
Mosquitto 2.0.21 and an `acl_file`): it accepts a subscription its access
list denies and then simply delivers nothing. So with a Mosquitto access
list that lacks `topic read <topic>/set`, the panel shows
`MQTT commands: on`, yet no command arrives and "received" stays at 0.
When commands do nothing, check this line of the access list first.

## Values on the Home server screen

The "Home server" screen (the same as for `/api/widgets`,
[LOCAL_API.md](LOCAL_API.md#show-values-from-a-home-server)) can also take
its values from MQTT:

1. Screens -> Screen rotation: switch on "Home server values".
2. MQTT tab: fill in "Topic for the Home server screen", for example
   `home/panel/screen`, and save. The panel connects again and subscribes
   to that one topic.
3. Publish the JSON text of `/api/widgets` to that topic, again before its
   `ttl` runs out. Example with the Mosquitto tools:

```text
mosquitto_pub -h 192.168.1.10 -u ha -P secret -t home/panel/screen \
  -m '{"title":"UPS","ttl":120,"items":[{"name":"Battery","v":92,"u":"%"}]}'
```

The text is checked exactly like one sent to `/api/widgets` (at most 512
bytes, 1 to 4 values, `null` for a value that is not known), with the same
optional layouts, colours, rounding, `keep` and `sec`
([LOCAL_API.md](LOCAL_API.md#show-values-from-a-home-server)). A text with a
mistake is refused as a whole and the screen keeps the values it has. The
Status tab shows a line **MQTT Home server topic**: `asking` (waiting for
the broker to accept the subscription), `on`, or `refused` (the broker's
access rules do not allow it), how many messages came, and why the last
one is not on the screen, for example `ttl: whole seconds, 10 to 3600`.

Rules:

- **Fresh values only.** A retained message is skipped: the broker keeps it
  and sends it again every time the panel connects, so it could be hours
  old. Publish without the retain flag (or with it: the broker passes a new
  message to a connected panel as a normal one), and publish again at
  least once per `ttl`. After a restart or a new connection of the panel
  the screen waits for the next message.
- **QoS 0 only.** The panel subscribes with QoS 0 ("at most once"), so the
  broker sends it every message with QoS 0, whatever QoS the sender used.
  A broker that still sends QoS 1 or 2 breaks the MQTT rules, and the
  panel closes the connection.
- **The subscription.** The broker must answer SUBSCRIBE within 10 s,
  otherwise the panel closes the connection and connects again after the
  usual growing wait. Answer 0 (QoS 0 granted) means `on`, answer 0x80
  means `refused`: the connection stays, but no message is taken. Any
  other answer breaks the MQTT rules (a broker may not grant more than
  was asked) and closes the connection. Messages that come after
  SUBSCRIBE went out but before the
  answer are taken, as MQTT allows the broker to send them that early.
- **One topic, no wildcards.** `+` and `#` are refused, as for the base
  topic.
- Alerts always come first: an alert covers this screen like any other,
  the SUBSCRIBE packet follows the same timing rule as every other packet,
  and a message is only read from what already arrived.
- With the screen switched off, messages still come but are not kept
  (status: `the Home server screen is off`). Values already shown are
  dropped when the screen is switched off; switched on again, it waits
  for a new message.

Home Assistant examples (`automations.yaml`), sent every minute:

```yaml
- alias: "Panel: climate"
  triggers:
    - trigger: time_pattern
      minutes: "/1"
  actions:
    - action: mqtt.publish
      data:
        topic: home/panel/screen
        payload: >-
          {"title":"Home","ttl":180,"items":[
           {"name":"Temperature","v":{{ states('sensor.living_temperature') | float(none) | tojson }},"u":"°C"},
           {"name":"CO2","v":{{ states('sensor.living_co2') | float(none) | tojson }},"u":"ppm"},
           {"name":"Power","v":{{ states('sensor.shelly_power') | float(none) | tojson }},"u":"W"}]}
```

For large digits on cards add `"layout":"cards"` to the text
([LOCAL_API.md](LOCAL_API.md#cards-with-large-values)).

A UPS or a power station looks best with the layout `battery`: the ready
`payload` for Home Assistant is in
[LOCAL_API.md](LOCAL_API.md#a-ups-or-a-power-station).

A script on a home server (for example a UPS, a NAS or a Proxmox host),
run by cron every minute:

```sh
#!/bin/sh
# Sends the UPS charge and the number of running Proxmox guests.
charge=$(upsc ups@localhost battery.charge 2>/dev/null || echo null)
guests=$(qm list 2>/dev/null | grep -c running)
mosquitto_pub -h 192.168.1.10 -u server -P secret -t home/panel/screen \
  -m "{\"title\":\"Server\",\"ttl\":180,\"items\":[
       {\"name\":\"UPS\",\"v\":$charge,\"u\":\"%\"},
       {\"name\":\"VMs running\",\"v\":$guests}]}"
```

Access list for that topic (Mosquitto): the panel may only read it, and
only your own senders may write it.

```text
user usp_livingroom
topic read home/panel/screen

user ha
topic write home/panel/screen
```

Every published build has it. A build can leave it out
(`-D USP_MINI_MQTT_WIDGETS=0`). Such a build has no field for it on the web page and does not keep the
setting.

## Short messages on the whole screen

The topic for the Home server screen can also carry a short message, as
`/api/notify` shows it ([LOCAL_API.md](LOCAL_API.md#show-a-message)): a
JSON text with the key `notice` and without `items` (issue 108, phase 3).
A text with `items` is always values, also when it has a `notice` field:
values have always ignored fields they do not know. The "Home server"
screen itself does not have to be switched on for this; the topic does.

```text
mosquitto_pub -h 192.168.1.10 -u ha -P secret -t home/panel/screen \
  -m '{"notice":"Прання завершено","sec":15,"id":"washer"}'
```

| Field | Meaning |
|---|---|
| `notice` | the text, 1 to 96 bytes (about 48 Cyrillic letters), without line breaks; the card wraps it to at most four lines |
| `sec` | seconds on the screen, 3 to 60; 10 when left out |
| `id` | optional name of the message, up to 16 bytes |
| `priority` | `low`, `normal` or `high`; `normal` when left out |
| `ttl` | how many seconds the message may wait for its turn, 10 to 3600; 300 when left out |

For example, a leak that must be seen even an hour later, and a doorbell
that nobody needs after 20 seconds:

```json
{"notice":"Протікання у ванній","priority":"high","ttl":3600,"sec":30,"id":"leak"}
{"notice":"Дзвінок у двері","priority":"high","ttl":20}
```

Rules (`src/MiniNoticeQueue.h`):

- **Messages take turns.** The most important one goes first, among equals
  the oldest one. After each message the usual screen stays for 10
  seconds, so messages never hide the state of the alerts for long.
- **A more important message does not wait for the end** of the one on the
  screen: it takes over once that one was shown for 3 seconds.
- **At most four messages wait.** When four wait already, a more important
  message takes the place of the last one in the line; any other is
  refused.
- **Late messages are not shown.** A message that is still waiting when
  its `ttl` is over is dropped. The `ttl` does not cut a message that is
  already on the screen.
- **No repeats.** A message that is the same as the last one shown (the
  same `id`, or the same text when there is no `id`) is refused within
  five minutes of it. Only the last one shown counts: after another
  message the first one is taken again. Give a message a new `id` (for example with a
  time in it) when it must be shown again sooner.
- **The newest text counts.** A message with the `id` of one that still
  waits replaces it, so the panel does not show an old state first.
- **Fresh only.** A retained message is never shown, as for the values.
- **Alerts come first.** An alert, or the test alert of the web page, that
  begins while a message is on the screen removes it at once. During it no
  message is shown, new ones wait. The first one comes 10 seconds after
  the end, if its `ttl` is not over. A message removed before it was shown
  for 3 seconds is shown again then. When an alert check lacks memory, the
  waiting messages are dropped and no new one is taken.
- **While the alert state is not known** messages are shown as usual, with
  the 10 seconds of the usual screen between them.

The Status tab and `mqttHeardError` say why the last message was not
taken, for example `the same notice within 5 minutes, skipped` or
`too many notices wait already, skipped`. In `/api/status`,
`noticesWaiting` is how many messages wait now, and `noticesLost` how many
were dropped since the start without being shown: their `ttl` was over, a
more important one took their place, or the alerts needed the memory.

Home Assistant example (`automations.yaml`):

```yaml
- alias: "Panel: washing done"
  triggers:
    - trigger: state
      entity_id: sensor.washer_state
      to: "finished"
  actions:
    - action: mqtt.publish
      data:
        topic: home/panel/screen
        payload: '{"notice":"Прання завершено","sec":20,"id":"washer"}'
```

## Commands from Home Assistant

Issue 108, phase 4. Off by default: switch on **Take commands from Home
Assistant** on the MQTT tab (setting `commands`). The panel then
subscribes to one more exact topic, `<topic>/set`, for example
`usp-mini/ultra-4d5e6f/set`, and with discovery on Home Assistant gets
three controls on the panel's device card:

| Control | Command sent to `<topic>/set` | What the panel does |
|---|---|---|
| Brightness (number, 0-100 %) | `{"brightness":40}` | sets the backlight until the settings are saved again or the panel restarts; the saved level is not changed. Night mode and the light sensor still decide as for the saved level |
| Show screen (select) | `{"screen":"weather"}` | shows that screen now for one turn, as `/api/screen?page=weather`; the screen must be switched on |
| Message (notify) | `{"notice":"Text","sec":15,"id":"x"}` | a short message, with exactly the rules of [Short messages](#short-messages-on-the-whole-screen) (also with `priority` and `ttl`) |

Rules:

- **A fixed list.** One message holds exactly one command; `sec`, `id`,
  `priority` and `ttl` belong only to `notice`. A text with any other field, or with two
  commands, is refused as a whole, so a typing mistake is never half
  carried out. There is no command for a restart, an update, the settings
  or Wi-Fi, and none will be added on this topic.
- **Fresh only.** A retained message on `<topic>/set` is never carried
  out: an old command must not come back after a reconnect. Do not send
  commands with the retain flag. Clearing a retained one with an empty
  message is harmless: the panel only notes `not a JSON object`.
- **Alerts come first.** During an alert the backlight still goes up to at
  least 35 %, whatever was asked; a screen asked for gives way to an
  alert; a message waits until an alert or the test alert is over.
- **Never on the screen topic.** When the topic for the Home server
  screen is `<topic>/set` itself, the panel takes no commands and
  announces no controls; the Status tab shows `MQTT commands: same topic
  as the Home server screen`. Choose another topic for one of them.
- **Separate from the screen topic.** The commands have their own
  subscription and their own status line (`mqttCommands...` in
  `/api/status`), so values for the Home server screen and commands do
  not mix. Use the access list above so only Home Assistant can write
  there.

The Status tab and `mqttCommandsError` say why the last command was not
carried out, for example `one command: brightness, screen or notice`,
`brightness: whole number, 0 to 100` or `screen: unknown screen name`.

From the command line:

```text
mosquitto_pub -h 192.168.1.10 -u homeassistant -P secret \
  -t usp-mini/ultra-4d5e6f/set -m '{"brightness":20}'
```

## Limits and how alerts stay first

The steps are in `src/MiniMqttSession.h`; the network side is in
`src/MiniMqtt.cpp`.

- One connection, MQTT 3.1.1, QoS 0, at most two subscriptions (the
  Home server topic, when it is set, and `<topic>/set` with commands on),
  each with its own SUBSCRIBE packet and answer.
- **Only opening the connection can wait**, at most 2 s: a TCP connect to
  an IPv4 address, no name lookup. It starts only with 3 s left before the
  next alert check (the rule of the Shelly and SvitloBot requests). The
  longest attempt since start is in `/api/status` as `mqttOpenMaxMs`.
- **Sending never waits.** Every message is one packet in one piece. On
  the ESP8266 it is written only when the TCP send buffer has room for all
  of it; on the ESP32 it is a send that must not wait. A packet that is not
  taken is offered again on a later pass; a broker that takes nothing for
  10 s is given up. Online, one loop pass sends at most one packet, and
  only with 0.5 s left before the next alert check.
- **Reading never waits**: at most 64 bytes that have already arrived per
  pass. A packet longer than 256 bytes closes the connection, except a
  message on the Home server topic: the panel keeps at most 562 bytes of
  one (the topic and a 512-byte text), in memory taken only while that
  message is read. A longer message, up to 16 KB, is read to its end and
  skipped (status: `text longer than 512 bytes`); a message over 16 KB
  closes the connection.
- Closing is immediate. A pass that closes the connection never opens a
  new one.
- The broker must answer CONNECT within 5 s and a ping within 10 s.
- After a failure the panel waits 5, 10, 20, 40 and then 60 seconds (plus
  up to a quarter) before the next attempt; 5 minutes after a refused user
  name or password.
- A connection needs 12 KB of free memory to open; an open one is closed
  when less than about 7 KB is free (`WifiReserve.h` plus 2 KB).
- **Alert checks get the memory first.** An open connection holds some
  memory, and on the Ultra that can be just what an alert check over TLS
  is missing (measured: 26.2-26.9 KB free with MQTT open, 27.1 KB
  without, against about 27 KB needed). When an alert check was not sent for
  lack of memory, the panel closes the MQTT connection at once and opens
  none while that lasts. `mqttError` then says
  `paused: alert checks need the memory`. The next try comes after 5
  minutes, then 10, 20, 40 and 60 minutes if it happens again; after 30
  minutes online the count starts over. The first of these waits ends
  after 30 seconds already when the last three alert checks were good and
  about 30 KB is free, 11 KB of it in one piece: then the memory was short
  for a moment only. Each further close asks for four times the proof: the
  waits of 10, 20 and 40 minutes may end after 2, 8 and 32 minutes, when
  the last 12, 48 and 192 alert checks were good and the same memory is
  free. The waits of 60 minutes always run in full. So a panel with too
  little memory for both loses at most one alert check per try, and Home
  Assistant shows the panel as `offline` in between.
- The largest message is 512 bytes (one discovery message); it is built in
  memory only while it is sent.
- On a settings change the panel says `offline` on the old topic,
  disconnects, and connects again with the new settings on a later pass.
- Status keys: `mqtt`, `mqttError`, `mqttConnects`, `mqttSent`,
  `mqttAgeSec`, `mqttOpenMaxMs`, and for the Home server topic
  `mqttListen`, `mqttHeard`, `mqttHeardAgeSec`, `mqttHeardError`, and
  for the command topic `mqttCommands`, `mqttCommandsHeard`,
  `mqttCommandsAgeSec`, `mqttCommandsError` in `/api/status`
  ([LOCAL_API.md](LOCAL_API.md)).

## Which builds have MQTT

| Board | full | NoShelly | NoPower |
|---|---|---|---|
| SmallTV Ultra and other ESP8266 | yes | yes | yes |
| Pro, SDC2, C2 | yes | yes | yes |
| NM-TV-154 (no build with Shelly) | | yes | yes |

On the NM-TV-154 MQTT was never run on a real board: build and host tests
only. Its main file has MQTT since 0.7.0. An own build can leave MQTT out
with the flag `-D USP_MINI_MQTT=0`; it then shows no MQTT tab.

A build without MQTT does not store the MQTT settings: there is no room
for that code either (owner's choice of 18.12.2026). When a panel is
updated from a build with MQTT to a build without it, the MQTT settings
and the broker password are dropped at the next save. After an update
back to a build with MQTT, enter them again on the MQTT tab or restore a
backup "with secrets" made by the build with MQTT.
A save from the page that brings an `mqtt` object is refused (400). A
restored backup may bring one (it can come from a build with MQTT); the
rest of the backup is applied and the `mqtt` object is left out.

## Build without MQTT

`-D USP_MINI_MQTT=0` leaves the MQTT code out: no "mqtt" settings, no
status keys, and the web page hides the tab. A settings file with an
"mqtt" object is still accepted; the object is ignored and not kept.

## Tests

- `tests/test_mqtt_packet.cpp`: the MQTT packets byte by byte, and the
  reader of the broker's answers and messages: in pieces, at the size
  limit, too large, without memory, broken, with QoS 1.
- `tests/test_mqtt_ha.cpp`: addresses, topics, the panel id, discovery and
  state messages, problem texts, the wait between attempts.
- `tests/test_mqtt_session.cpp`: the steps against a made-up broker that
  accepts, refuses, stays silent, stops reading, sends rubbish, answers in
  pieces or drops the line; nothing opened or sent while it does not fit
  before the alert check; settings change and switching off; removal of
  discovery messages; the wrap of the millisecond clock. For the Home
  server topic: one SUBSCRIBE per connection and again after a reconnect,
  none while it does not fit before the alert check, a refused
  subscription (no message taken after it, nor before SUBSCRIBE went
  out), SUBACK codes other than 0 and
  0x80, a missing SUBACK (closed after 10 s, growing wait), retained, too
  large, refused and split messages. For the commands: two SUBSCRIBE
  packets (ids 1 and 2), each message given with its topic, a retained
  command never carried out, a refused command subscription that leaves
  the screen topic working, a missing answer for it, the controls
  announced only with commands on, and a Home server topic equal to
  `<topic>/set` (no commands taken, no controls).
- `tests/test_mqtt_command.cpp`: the command list: each command, refused
  extra fields, two commands in one message, wrong values, the screen
  names for Home Assistant.
- `tests/test_notice.cpp`: short messages: reading, telling them from
  screen values (also values with a `notice` field), refusals.
- `tests/test_notice_queue.cpp`: which message is shown when: priority,
  the pause between messages, a full line, `ttl`, no repeats within five
  minutes, waiting during an alert, a sender that never stops, the wrap of
  the millisecond clock. `tests/screen_cases.cpp` (`checkNotices()`): the
  same on the drawn screen, with an alert, the test alert, a message shown
  at once and the update reminder.
- `tests/test_mqtt_settings.cpp`: the settings JSON: the password only in
  the full copy, restore with and without secrets, refused objects, the
  Home server topic and `commands` (also in an older settings file);
  `tests/test_mqtt_settings_no_widgets.cpp`: the same in a build without
  the Home server topic.
- `tests/mqtt_settings.cjs`: the MQTT tab of the web page, also the Home
  server topic field, the commands box and their status lines.

For the opt-in dedicated test broker/panel runner and offline checks, see
[MQTT widget acceptance](MQTT_WIDGET_ACCEPTANCE.md).

Not checked by these tests: the TCP calls of the two chips in
`src/MiniMqtt.cpp`, a real broker and a real Home Assistant, a 24-hour
run on a panel.
