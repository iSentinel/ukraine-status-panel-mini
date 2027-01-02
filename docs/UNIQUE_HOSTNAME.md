# Network name of the panel

## The automatic name

The panel picks its network name by itself:

    usp-<model>-<last 6 hex digits of the Wi-Fi MAC>

For example `usp-ultra-4d5e6f` for a SmallTV-Ultra with the Wi-Fi MAC
`02:00:00:4d:5e:6f`. The name shows which device it is in the router's list
of devices, and the MAC part keeps two panels in one network apart (see
"The MAC part is short" below for the rare exception).

| Build | Model word | Example |
|---|---|---|
| ESP8266 (SmallTV-Ultra, the first SmallTV, SDPro) | `ultra` | `usp-ultra-4d5e6f` |
| JUZIPi SD PRO (SDC2) | `sdc2` | `usp-sdc2-4d5e6f` |
| SmallTV ESP32-C2 | `c2` | `usp-c2-4d5e6f` |
| NM-TV-154 | `nmtv` | `usp-nmtv-4d5e6f` |
| SmallTV Pro | `pro` | `usp-pro-4d5e6f` |

The ESP8266 build cannot tell the three ESP8266 devices apart, so all of them
are called `ultra`, after the tested and most common one.

The model word is set per build in `src/BoardTarget.h` (`FW_HOST_MODEL`).
The list of all model words is in `src/MiniHostname.h` (`kHostModels`); add a
new board in both places.

The same name is used for DHCP, mDNS (`http://<name>.local/`), the Host
header check of the web page, the boot screen and the status page. Only
Latin letters, digits and hyphens are used, at most 16 characters, well under
the limit of 31.

On the ESP8266 the panel answers questions about its name with its own small
code (`src/MiniMdns.h`): the address for `<name>.local`, and the web page for
programs that look for `_http._tcp` in the network. It has no IPv6 address
and does not look for a second device with the same name (see "The MAC
part is short" below). The ESP32 boards use the library of their core.

The setup hotspot keeps its name `USP-mini-Setup`: the QR code on the screen
and the install guides depend on it, and it is shown only while the panel has
no Wi-Fi.

## Which saved names are automatic

The settings keep the name the owner saved, not the name in use. These saved
names mean "use the automatic name":

- empty, or `usp-mini`;
- `usp-mini-` and 12 hex digits (the automatic name of 0.6.0).

So a backup restored on another panel never copies the other panel's
automatic name: the backup holds an empty or old automatic name, and the new
panel makes its own.

## Reserved names

`usp-<model word>` and `usp-<model word>-` with 6 hex digits are the form of
the automatic name. The web page refuses to save such a name as a custom one
("Hostname reserved for the automatic name; leave it empty"); leave the field
empty instead. Network names do not depend on letter case, so the same
name in capitals or mixed case (`USP-Ultra-4D5E6F`, `Usp-Pro`) is refused
too. 0.6.0 accepted these names as ordinary ones, so a name of this
form that is already saved, or that comes in a backup, was typed by the owner:
it is kept as it is, and the page lets you save it again unchanged.

Letter case counts only in one place: a saved `USP-Mini` (any case other
than lower case `usp-mini`) was typed by hand in 0.6.0 and kept as a custom
name; it stays a custom name after the update, and the web page shows it in
the field instead of an empty field.

Any other valid name was typed by hand and is kept as it is; such names must
be unique by the owner's choice. Invalid saved names (spaces, dots, letters
other than Latin, a hyphen at the start or end, longer than 31) fall back to
the automatic name. Nothing is written to the settings at boot.

If the Wi-Fi MAC cannot be read, the panel logs it and uses `usp-<model>`;
the name may then be shared with another panel of the same model.

## The MAC part is short, not unique everywhere

Only the last 3 bytes of the MAC are used (the owner's choice: a short name
that is easy to read in the router list). These bytes are different for
every chip of one vendor prefix, but two chips with different vendor prefixes
(Espressif has several) can end in the same 3 bytes and then get the same
name. In one home network this is very unlikely. If it happens, two panels
answer to one `.local` name: type a custom name on the Wi-Fi tab of one of
them. The IP address keeps working in any case.

## After the update from 0.6.0

A panel with the automatic name `usp-mini-<12 hex digits>` gets the new short
name after the update. Bookmarks and router entries made by the old name stop
matching; an address reservation made by MAC keeps working. A name the owner
typed keeps working. Settings, OTA updates and backups need no other change.

## Earlier evidence (0.6.0-rc6, old name form)

RC4 live panel: manually saved the generated hostname via a single normal
configuration transaction and rebooted. Private full configuration backup
was verified, and before/after settings match except hostname. The new
Host header returned HTTP 200; old name returned HTTP 403. A multicast
mDNS reply returned the panel IPv4. This is RC4 configuration evidence,
not live RC6 firmware qualification.
