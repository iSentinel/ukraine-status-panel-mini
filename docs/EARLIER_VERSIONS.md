# Going back to an earlier version

Settings page, **System** tab, card **Firmware update**.

1. Press **Export settings** in the card "Settings backup" and keep the
   file. With a page password set, the full copy also has the passwords.
2. Tick **Show earlier versions** and press **Check for updates**.
3. Pick the version. The page shows the way, for example `0.7.1 → 0.6.2`,
   and a link to the text of that release.
4. Press **Install the earlier version** and confirm.

The browser downloads the file from GitHub, compares its SHA-256 with the
list and sends it to the panel, as for an update. The panel checks the
file as it checks every update. After the restart the page says which
version runs. The tick is not saved: after a reload of the page the check
offers only new versions again.

To return to the newest version, press **Check for updates** without the
tick. The panel will also remind you of it on its screen, as of any new
version.

## What is offered

Only releases that the project has chosen for this board, only the build
that the panel already has (for example the one with Shelly), and only
versions older than the running one. A panel with a test version is
offered the release before it as well. Test versions are not in the list.

| Board | Earlier versions |
| --- | --- |
| SmallTV, SmallTV-Ultra, SDPro (ESP8266) | from 0.6.2 |
| SDC2 | from 0.6.2 |
| SmallTV ESP32-C2, NM-TV-154, SmallTV Pro | none: going back was not tried on them |

0.6.1 and older are left out: they refuse the longer answer of SvitloPulse,
so the outage schedule stops, and 0.6.1 lost alert checks on some panels.
Any other file can still be sent with **Or upload a file**.

## What happens to the settings

The Wi-Fi networks, passwords, alert region, screens and other settings
that both versions know are kept. The earlier version does not know the
newer settings, and they are gone from the panel when it next saves its
settings. After a return to the newer version they have their first values
again.

From 0.7.0 to 0.6.2 these are: the views and signs of the alert map, the
look of the large clock, the choices of the sport screen, your events, the
choice of status dots and your own alert server. To have them back, import
the file from step 1 after the return.

The event history stays. 0.6.2 takes a record of a lost Wi-Fi for a record
of the mains and the alert at that moment, which it also holds.

## If something goes wrong

- **The file did not arrive whole, or its checksum is wrong.** Nothing is
  installed, the panel goes on with its version. Try again.
- **The panel does not come back within two minutes.** Wait a few minutes
  more and open the page by its address on the screen. When the screen
  shows a QR code, the panel is looking for the Wi-Fi and has opened its
  own hotspot.
- **The page says that another version runs.** The panel did not start the
  file. Reload the page and look at the version before a new try.

## For developers

`tools/make_history_lists.py` writes `firmware/history-<board>.json` from
the released files; `EARLIER` in it is the choice of versions. How to add
one: [BUILD.md](BUILD.md), "Publishing a release". The panel itself never
reads these lists, only the browser does, and only after the tick.
