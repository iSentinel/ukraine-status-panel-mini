# AIDA64 RemoteSensor

The screen is in a firmware only when it is built with
`-D USP_MINI_AIDA64=1`. Every Ultra build of `platformio.ini` sets it
(`usp_mini_release` and the builds that extend it), and so does every
SDC2, C2, NM-TV-154 and Pro build. On these four boards the screen is
checked by build and host tests only: no such panel has run it yet. A new configuration
leaves monitoring off until the owner enables it, and a panel updated
from an older firmware keeps it off too.

## Setup

1. Open the AIDA64 tab of the settings page (shown only by a firmware
   built with the screen) and download the ready profile `usp-mini.rslcd`
   with the button of step 1. The same file is in `assets/aida64/`.
2. In AIDA64 open File, Preferences, Hardware Monitoring, LCD, tab
   RemoteSensor. Tick "Enable RemoteSensor LCD support" and keep port
   8080. Use a trusted LAN since the stream is plain HTTP.
3. On the page LCD Items press Import and choose the downloaded file.
4. Let AIDA64 through the Windows firewall for private networks only. If
   the question of Windows was cancelled or the panel says that the PC does
   not answer, follow the firewall guide:
   [English](AIDA64_FIREWALL_EN.md), [Українська](AIDA64_FIREWALL_UA.md),
   [Русский](AIDA64_FIREWALL_RU.md).
5. On the AIDA64 tab switch on "Read PC sensors", enter the PC's IPv4
   address and TCP port (default 8080), then use Save settings.
   The panel takes only an IPv4 address, not the name of the PC: finding
   a name in the network would make the panel wait and could delay an
   alert check. Reserve the address for the PC in the router (DHCP
   reservation, "static lease"), otherwise it can change after a restart
   of the PC or the router and the readings stop.
6. The card "Readings now" of the tab shows the state of the link and one
   row for every reading, a few seconds after saving. A reading the PC
   does not send is named there with its label. Without a link the card
   says why in plain words and when the panel tries again. Status shows
   the readings in one line.

A stale stream stops showing values after 15 seconds. Zero remains
visible. An alert with priority enabled takes over the display
immediately.

Without AIDA64: `tools/pc_sensors.py` gives the panel the readings of
LibreHardwareMonitor or HWiNFO in the same way, see
[SERVER_SCREENS.md](SERVER_SCREENS.md).

## The ready profile

The profile is a RemoteSensor layout with one text item for every sensor.
The panel finds a reading by the label of its item:

| Label | Reading | Unit sent | AIDA64 sensors in the profile |
| --- | --- | --- | --- |
| `CPU_LOAD` | CPU load | `%` | `SCPUUTI` |
| `CPU_TEMP` | CPU temperature | ` C` | `TCPUPKG`, `TCPU`, `TCPUDIO` |
| `CPU_POWER` | CPU power | ` W` | `PCPUPKG`, `PCPU` |
| `RAM_LOAD` | Memory in use | `%` | `SMEMUTI` |
| `SSD_TEMP` | Drive temperature | ` C` | `THDD1` to `THDD4` |
| `NET_RX` | Download rate | ` KB/s` | `SNIC1DLRATE` to `SNIC8DLRATE` |
| `NET_TX` | Upload rate | ` KB/s` | `SNIC1ULRATE` to `SNIC8ULRATE` |
| `FPS` | Frame rate in a game | ` FPS` | `SRTSSFPS` |
| `GPU_LOAD` | GPU load | `%` | `SGPU1UTI` |
| `GPU_TEMP` | GPU temperature | ` C` | `TGPU1`, `TGPU1DIO`, `TCPUGTC` (graphics built into an Intel CPU) |

- A PC has only some of these sensors, and its network adapter can have
  any number. So the profile names several sensors for one reading. The
  panel takes the largest valid value among items with the same label:
  the hottest CPU sensor and drive, the busiest adapter. An item without
  a value is passed over.
- The file is plain ASCII so that it reads the same in every Windows code
  page. Temperatures are therefore sent as `48 C`. The panel also reads
  the spellings `48°C` and `48 °C` of a layout made by hand.
- An item with another label is ignored, so the layout may hold more
  items for other viewers.
- To use another sensor for a reading, change the item in AIDA64 (LCD
  Items, Modify) and keep its label and unit. No firmware change is
  needed.

The profile is made by the settings page (`aidaProfile()` in
`src/webui.html`). The file in `assets/aida64/` is a copy that
`tests/aida64_profile.cjs` compares with the page; after a change of the
profile run that test with `--update` to write the file again.

Checked on 23.12.2026: the owner's AIDA64 on Windows imported the file
(LCD Items, Import) and listed every item. A sensor the PC lacks is sent
as `N/A` in place of the number, and a network adapter the PC lacks is
sent as an empty item; the panel passes over both (a frame of that PC is
kept in `tests/test_aida64_stream.cpp`). That PC has graphics built into the CPU: it
sends the GPU temperature through `TCPUGTC` (seen on the panel, mask
767) and has no sensor for the GPU load. The items for a separate video
card (`SGPU1UTI`, `TGPU1`, `TGPU1DIO`) are not confirmed on a PC yet.

Checked on the Ultra the same day with this profile: CPU load,
temperature and power, memory load, drive temperature, both network
rates, FPS (as 0, no game ran) and the GPU temperature reach the panel.
Not checked on a device: a GPU load, an FPS above zero with the game
layout, and the look of the screen on a photo.

## The PC screen on the panel

- Usual layout: two cards with a load in large digits, a bar and a
  temperature in the corner. The first card is the CPU. The second is the
  GPU when the PC sends the GPU load, the memory otherwise (a GPU
  temperature alone is shown only on the settings page). Under the
  cards: the memory load (only when the GPU took its card), the drive
  temperature and CPU power in whole watts, then the download and the
  upload rate.
- Large temperature: the box "Large temperature" of the AIDA64 tab
  (`aida64.largeTemperature`, off by default) puts the temperature of the
  CPU and GPU cards in large digits, in the colour of its level, and the
  load in the corner. The bar still shows the load. A card without a
  temperature (the memory, or a sensor the PC does not send) keeps its
  load large. A temperature too wide for the card (below -99 or above
  999, a broken sensor) is a dash. The game layout does not change.
- Colours: a load turns yellow from 70 % and red from 90 %, the CPU
  temperature from 70 and 85 °C, the GPU temperature from 75 and 88 °C,
  the drive temperature from 55 and 70 °C. The owner changes these
  limits in the card "Colours on the PC screen" of the AIDA64 tab. They
  are saved as `aida64.limits`, for example `{"cpu":[70,85]}` (yellow
  from, red from), with 1 <= yellow < red and red at most 100 for a load
  and 150 for a temperature. Settings saved before this change get the
  values above.
- A reading the PC does not send: a dash in its card, or its place on
  the line stays empty.
- Game layout (while FPS is above zero): the frame rate, its lowest and
  average value of the last minute and its graph, then GPU and CPU with
  load and temperature (CPU and memory load on a PC without GPU
  readings).

## Priority PC screen

The box "Priority PC screen" of the AIDA64 tab (`aida64.priority`, off by
default) keeps the PC screen in view while readings are fresh: the other
screens wait and come back by themselves 15 seconds after the readings
stop, for example when the PC is switched off. It works also with the
box of the row "PC sensors (AIDA64)" off.

An alert is never hidden by it:

- With "Priority alert screen" on (Alerts tab) the alert takes the whole
  screen, as without AIDA64.
- With "Alert in rotation" the alert screen keeps its turn and the PC
  screen is shown in the turns of the other screens.
- Otherwise the alert is shown by the colour and the icon, as on any
  other screen.

A screen asked for from the web page ("show this screen") is not shown
while the PC screen has priority, as during a priority alert. This is on
purpose: the box means "only the PC screen". The test alert of the web
page is shown.

## The PC screen in the rotation

The screen has a row of its own, "PC sensors (AIDA64)", in the list
Screens -> Screen rotation:

- The box of the row decides whether the screen takes its turn. It is on
  by default. With the box off the sensors are still read and shown on
  Status; only the screen leaves the rotation. This choice is saved as
  `aida64.inRotation`, apart from the other screens (`miniScreens`).
- The arrows move the row like any other. The place is saved with the
  screen order.
- The screen takes its turn only while readings are fresh. With no fresh
  readings the rotation skips it and the other screens keep their order.

### Screen order saved by an older firmware

The screen order now has 15 places (14 before). An order saved by a
firmware without this screen is read as it is and the PC screen is put
last; no other screen moves (`kAddedScreens` in `src/MiniScreenOrder.h`,
tests `tests/test_screen_order.cpp` and `tests/test_aida64_display.cpp`).
This holds for every build, also for one without AIDA64: such a build
keeps the place in the saved order and never shows the screen.

A firmware older than this change does not know the new place. After a
downgrade it refuses a saved order that names it and uses its default
order until the order is saved again.

## Acceptance for the next Ultra soak

Check that the built image contains the AIDA64 tab and the row "PC
sensors (AIDA64)" in the screen order. Switch the row off, save and check
that the screen leaves the rotation while Status still shows readings;
switch it on again and check that it returns in its saved place. Verify that a reboot
retains the endpoint and that an invalid update leaves all settings unchanged. Check that the LCD
page appears, updates individual readings and yields to a priority alert.
Compare Status with the PC under idle and load. Interrupt RemoteSensor and
restart it. Confirm stale values disappear, retries back off and fresh frames
return without a cube reset. Disable the client and verify frame counts stop.

During 24 hours sample /api/status alongside alert timing, heap, largest free
block, uptime and resets. Track miniAida64Connected, miniAida64Fresh,
miniAida64Frames, miniAida64Retries, miniAida64AgeMs, miniAida64ServiceMaxMs
and miniAida64HeapMin. Age and heap minimum use UINT32_MAX before measurement.
The miniAida64Mask bits 0 through 9 follow the order of the table of labels above
(bit 7 FPS, bit 8 GPU load, bit 9 GPU temperature; the largest value is 1023). Only valid,
fresh values are emitted. Divide fields ending in 100 by 100 for display.

## Connection recovery

An observed disconnect or RemoteSensor ReLoad immediately invalidates the
snapshot and discards partial lines. A silent stream expires after 15 seconds.
Retry delays are 5, 10, 20 and then 30 seconds while the same session is
active. Alert scheduling can defer an attempt. Only a usable sensor frame
resets the delay within a running session. Suspending the monitor releases
its state and a new monitor starts with an immediate attempt.

On the ESP8266 the PC stream takes memory that downloads need. Before a
download that is short of memory, except an alert check, the panel closes the
connection to the PC and opens it again afterwards. The last readings stay on
the screen meanwhile, but no longer than 15 seconds after they arrived. After an alert check was put off for lack of memory, the
connection opens again only when there is room for both.

Read these fields in /api/status during the loss and recovery test.

- `miniAida64RetryInMs` is the remaining delay before another attempt is
  eligible. Zero also applies when no retry is pending.
- `miniAida64Error` reports the last session problem. Values are `connect`
  (request setup failed), `timeout` (pending request exceeded its deadline),
  `closed` (transport lost), `stale` (no usable sample for 15 seconds) and
  `reload` (server requested a reload). A fresh frame clears the field.

With the PC off and the LAN up, verify increasing delays up to the cap.
Restore RemoteSensor and confirm the first fresh frame clears the problem,
restores the LCD slot and contains no values from the earlier connection.

### Optional FPS display

Add a Simple Sensor Item for AIDA FPS or RTSS FPS, with the unit FPS.
Positive readings select the FPS layout in the existing PC rotation slot;
zero or missing readings restore the normal PC layout. Positive FPS alone
does not prove a game is running. The graph retains up to 60 one-second
readings in RAM, clears on disconnect, and never writes to flash.
Air alert priority remains unchanged.
