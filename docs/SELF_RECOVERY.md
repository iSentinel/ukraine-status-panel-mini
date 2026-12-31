# How the panel recovers by itself

What the panel does without your help when something fails, and where to see
it: settings page, tab **Status**, under **Details** in the card "Device".

## A source does not answer

A request to a server that stays silent can stop the screen for up to 10
seconds. So the panel asks a failing source less and less often: each pause
is twice as long as the one before, up to the longest one.

| Source | First pause | Longest pause |
| --- | --- | --- |
| Weather, second weather place | 1, 2, then 5 minutes | 15 minutes |
| Power schedule | 5 minutes | 10 minutes |
| Air quality, bank rates, crypto, fuel prices, sports | 10 minutes | 60 minutes |

- **Alert checks are not part of this.** They keep their own short pauses, and
  so do the list of targets and the alert map.
- The first good answer brings the usual pace back. So does a change of the
  source in the settings, and a restart of the panel.
- When the Internet is gone, every source fails and none of them is to blame.
  The pauses then do not grow, so the data is back soon after the Internet.
- A request that the panel did not send, for example for lack of memory, makes
  the pause neither longer nor shorter.
- Some data comes in parts: the power schedule in two, fuel prices in one or
  two files. The usual pace is back only when no part is missing.
- The Shelly, SvitloBot, MQTT and the check for new firmware have pauses of
  their own, as before. So has the backup source of the power schedule
  ([POWER_BACKUP.md](POWER_BACKUP.md)).

The row **No answer now, asked less often** names the sources that do not
answer and their pause now. It is not there when all of them answer. The row
**Failed requests since the start** counts all failures.

## The panel restarted

The row **Last reset** says why the panel started the last time:

| What you see | What it means |
| --- | --- |
| Power was switched on | the panel got power, also after a short power dip |
| The supply voltage dropped | a weak power supply or cable; only the ESP32 models can tell |
| Program error, the panel restarted itself | an error in the firmware or no memory left; details are in the row "Last crash" |
| The panel froze and restarted itself | the panel stopped working for some seconds and its watchdog restarted it |
| Restart from this page | the button "Reboot" |
| New network settings, Settings restored from a file, Firmware update, Factory reset | you did this in the settings page |
| The saved Wi-Fi network is back | the panel was in setup mode and found your Wi-Fi again. If it had frozen or had a program error before that, the row shows that reason instead |
| Back to normal work after a program error | the pause of 3 to 15 minutes after a crash is over |
| Rescue mode ended | nobody used the rescue hotspot for 10 minutes |
| Restart | the reason is not known, for example right after an update from an older version |

If "Program error" or "The panel froze" comes back again and again, copy the
row "Last crash" into a
[new issue](https://github.com/isentinel/ukraine-status-panel-mini/issues).

After 3 restarts in a row the panel starts in the rescue mode
([README_EN.md](../README_EN.md)). It never deletes your settings or goes back
to an older firmware by itself.

## For developers

- Pauses: `src/MiniSourceFails.h` (`tests/test_source_fails.cpp`). A source
  calls `pauseAfter()` where its request ends.
- Reasons: `src/RestartWhy.h` (`tests/test_restart_why.cpp`). Call
  `platformNoteRestart()` right before every `ESP.restart()`.
- Fields `miniPauses` and `miniRestart` of `/api/status`:
  [LOCAL_API.md](LOCAL_API.md).
