# AIDA64 RemoteSensor on Ultra

The screen is in a firmware only when it is built with
`-D USP_MINI_AIDA64=1`. The variant `usp_mini_ultra_soak` in
`platformio.ini` is such a build for test runs on the Ultra; it is not a
release. Normal builds omit the client and its web controls. A new configuration
leaves monitoring off until the owner enables it.

## Setup

1. Enable RemoteSensor on the PC. Use a trusted LAN since the stream is plain HTTP.
2. Configure Page0 with text labels CPU_LOAD (%), CPU_TEMP (°C), CPU_POWER (W),
   RAM_LOAD (%), SSD_TEMP (°C), NET_RX (KB/s) and NET_TX (KB/s).
3. Open the AIDA64 tab of the settings page (shown only by a firmware
   built with the screen), switch on "Read PC sensors", enter the PC's IPv4
   address and TCP port (default 8080), then use Save settings.
4. Open Status and check the readings. Missing sensors are omitted. A stale
   stream stops showing values after 15 seconds. Missing readings show a
   dash. Zero remains visible. An alert with priority enabled takes over
   the display immediately.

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
The miniAida64Mask bits 0 through 6 follow the label order above. Only valid,
fresh values are emitted. Divide fields ending in 100 by 100 for display.

## Connection recovery

An observed disconnect or RemoteSensor ReLoad immediately invalidates the
snapshot and discards partial lines. A silent stream expires after 15 seconds.
Retry delays are 5, 10, 20 and then 30 seconds while the same session is
active. Alert scheduling can defer an attempt. Only a usable sensor frame
resets the delay within a running session. Suspending the monitor releases
its state and a new monitor starts with an immediate attempt.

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
