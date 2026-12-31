# Move the settings to another panel

A settings file has one format for every model, so a copy from an Ultra can be
loaded into an SDC2 and the other way round. This page says what moves, what
stays, and what to correct afterwards. The last part is the checklist for a
test on real panels.

## Before you start

1. Install the same firmware version on both panels.
2. Save a copy of the settings of the panel that will **receive** the file.
   With it you can go back.
3. Choose the copy. Both are saved on the settings page of the first panel.

| | Usual copy | Full copy |
|---|---|---|
| Passwords and keys | left out | in the file, as plain text |
| Good for | the look of a second panel | replacing a panel |

Never send a full copy to anybody and never attach it to an issue.

The receiving panel takes at most 8,192 bytes. A larger file is refused and
the old settings stay.

## What happens on the receiving panel

It saves the file and restarts by itself.

- **The usual copy brings** the place, the screens and their order, the data
  sources, the colours and the brightness.
- **It keeps** the passwords of the page, of the setup hotspot and of MQTT,
  and the SvitloBot key.
- **The list of Wi-Fi networks is replaced.** A network that both panels know
  keeps its password. A network that only the receiving panel knew is lost,
  and a new one has no password.

> **Is the receiving panel in another home or network?** After the usual copy
> it no longer knows its own Wi-Fi and opens its setup hotspot. Join the
> hotspot and enter the Wi-Fi again. To avoid this, first add the network of
> the receiving panel to the list of the first panel, and then save the copy.

## Correct this after the move

- **Picture:** rotation, brightness, backlight and colours. The screens of the
  models differ, and these settings move too.
- **Network name:** a name that you typed is copied, so two panels have the
  same one. Give one of them another name. The automatic name is not copied.
- **MQTT:** a topic that you typed is copied too. Give every panel its own one.
- **Exchange rates:** when the new model has no monobank rates, choose another
  bank. For the Polish zloty alone choose the **NBU**, because PrivatBank has
  only the dollar and the euro.
- **Functions that the new model does not have** (for example Shelly): their
  settings are left out and do not come back with a copy from that panel.

## Checklist for a test on two panels

For [issue 314](https://github.com/iSentinel/ukraine-status-panel-mini/issues/314).
After each run load the saved copy of the receiving panel again.

| | Check | Ultra to SDC2 | SDC2 to Ultra |
|---|---|---|---|
| 1 | Usual copy: it restarts by itself and stays in its own Wi-Fi | | |
| 2 | Its own page password still works | | |
| 3 | The place, the screens and their order are the copied ones | | |
| 4 | Full copy: Wi-Fi, page password, SvitloBot and MQTT work at once | | |
| 5 | Full copy with everything filled in: the size of the file | | |
| 6 | A file above 8,192 bytes: a clear message, the old settings stay | | |
| 7 | Picture: what had to be set again | | |
| 8 | The same typed network name on both: what happens | | |
| 9 | MQTT on both: no disconnects, two devices in Home Assistant | | |
| 10 | Alert checks run after the move (`miniAlertGoodChecks` grows) | | |
| 11 | Rates "monobank, zloty only": after choosing the NBU new rates come within an hour | | |

Write down for each run: model and build of both panels, which copy, the size
of the file and what had to be corrected by hand. Leave out names, addresses
and passwords. A new fault gets its own issue.

Checked on a computer so far, by `tests/test_settings.cpp`: the usual copy
keeps the passwords and replaces the list of networks, and a full copy with
long texts fits into the limit and loads back unchanged. Nothing of it has
been tried on two real panels yet.
