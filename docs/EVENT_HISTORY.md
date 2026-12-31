# Event history

The panel can keep a history of what happened: when the mains power went
off and came back, when an alert of your place began and ended, when the
home Wi-Fi was lost, and when and why the panel itself started. The history
stays on the panel. Nothing is sent anywhere. It has no network name, no
address and no password.

## Switch it on

1. Open the settings page of the panel, tab **Status**.
2. In the card **Event history** tick "Keep the history on the panel".
3. Press **Save settings**.

The history is off on a new panel and after an update, because it writes
to the panel's memory.

The same card shows the newest 100 events, saves the whole history as a
CSV file for a spreadsheet and deletes it. The times in the card follow
the time zone of the panel; the CSV file has UTC time. A factory reset
deletes the history too; when that fails, nothing is reset.

## What is needed for the mains power

The panel sees the mains in one of these ways:

| What is set up | What the history follows |
| --- | --- |
| SvitloBot tab, "Shelly" or "ping" of a device | that Shelly meter or device |
| Power tab, Shelly address | the voltage of the Shelly meter |
| SvitloBot tab, the panel reports itself | the panel has power as long as it runs; the length of a power cut is not known |
| nothing of these | alerts and restarts only |

For the length of power cuts the panel, the router and the meter must keep
running without the mains, for example from a UPS or a power bank.

## Losses of the Wi-Fi

The table shows when the Wi-Fi was lost, for how long, and the reason code.
The CSV file has a line for the beginning ("wifi lost") and one for the end
("wifi back").

- A loss shorter than 10 seconds has no line of its own. When the panel
  itself joins the network again, that takes 2 to 6 seconds.
- At most 6 losses are written one after another, then one in 4 hours.
- All others are only counted: "Other Wi-Fi losses in an hour", or the last
  column of the CSV file.
- A loss without a length was ended by a restart of the panel, or the panel
  was too busy to see its end. A loss
  before the panel knows the time after a start is left out.

Common reason codes: 200 the router is not heard any more, 201 the network
is not found, 2, 4 and 15 the router did not finish the join, 8 the panel
itself left to join again, 0 only the address was lost. More of them:
[WIFI_LOG.md](WIFI_LOG.md).

## Why the panel started

The table names the cause, for example "Restart from this page", "Firmware
update" or "Program error". The CSV file has it in the column `start_cause`,
with the words of `miniRestart` in [LOCAL_API.md](LOCAL_API.md). Starts
written by version 0.7.0 and older have only "restarted", "got power" or
"after a fault".

Only the panels with an ESP32 can tell a drop of the supply voltage
(`low-power`) from a power-on. On the SmallTV Ultra (ESP8266) both are
"Power was switched on".

## Statistics of the mains power

The Power tab has the card **Power statistics**: for each day, week or
month the time without power, the number of outages and the time that is
not known. A green and a red bar show the time with and without power, a
grey one the rest. The browser counts it from the history, so nothing more
is stored on the panel. The card shows the last 200 days; the CSV file has
all records.

A week begins on Monday. Days follow the time zone of the panel, also on
the two days when the clocks change. An outage is counted in the day it
began, its hours in the days they belong to.

The panel itself can show the same: Power tab, "Screen layout",
**Statistics of 7 and 30 days**. The screen then has the usual countdown
and under it how long there was no power today, a bar for each of the last
7 days (today on the right) and the total hours without power in 7 and in
30 days. In a bar orange is time without power, green time with power,
gray not known or still to come. The numbers are counted again after each
event, at midnight and every 10 minutes, a small part of the history at a
time, so alert checks do not wait for it. The panel counts in whole minutes
to save memory, so its totals can differ from the settings page by a few
minutes.

## Time without records

While the panel is off or has no answer from the meter, it does not know
what happens. This time is left out. It is never counted as "no power".

- An answer missing for less than two minutes is ignored.
- A state is taken as true for at most 65 minutes after its last record.
  The panel writes "still the same" once an hour.
- The table joins two equal states when the pause between them is under 10
  minutes, such as a restart after a firmware update.

## How long the history is

Two files of 16 KB, 8 bytes for a record: 2 048 to 4 096 records. A quiet
day takes 24 records and a day with many alerts about 50, so the history
goes back 40 days or more. When both files are full, the oldest half is
deleted.

The memory of the panel wears out with writing, so the panel writes only
when something changed and once an hour, and at most 30 changes in an
hour. Losses of the Wi-Fi have the limit named above, in the long run 12
records a day. A panel that has many alerts and a bad Wi-Fi every day writes
about 62 records a day; its history then goes back 33 days or more.

## Going back to an older version

Version 0.7.0 and older can read a history with the new records. Checked
with the pages and the statistics of 0.6.2 and of the last version before
this change:

- Alerts, the mains power and the Power statistics card are right.
- Every start written by the newer version is "Panel restarted", without the
  cause. In the CSV file its column `start` is empty.
- Losses of the Wi-Fi are not in the table. In the CSV file they are lines
  with the number 5 or 6 as the record.
- The statistics on the screen of the panel leave out the time from such a
  loss to the next record, at most about an hour. It is shown as not known.

## If something is wrong

| What you see | What to do |
| --- | --- |
| "No records yet" | The history is switched off, or the panel does not have the right time yet |
| Alerts are there, the mains power is not | Set up a Shelly meter or the SvitloBot monitoring (table above) |
| "The memory of the panel did not take the last records" | Restart the panel. If the message comes back, download the CSV file and delete the history |

## For developers

- Rules and file format: `src/MiniEventLog.h` (`tests/test_event_log.cpp`).
- Connection to the panel: `src/MiniHistory.cpp`
  (`tests/test_history_service.cpp`). A record is written only
  when the write surely ends before the next alert check. Up to four
  records wait in memory until then.
- Card of the settings page: `tests/event_history.cjs`; statistics:
  `tests/power_stats.cjs`.
- Statistics on the screen: `src/MiniPowerStats.h`
  (`tests/test_power_stats.cpp`, pictures `tests/screens/power-stats-*`).
- Requests: [LOCAL_API.md](LOCAL_API.md#event-history).
- `-D USP_MINI_HISTORY=0` builds the firmware without the history and
  without its card.
