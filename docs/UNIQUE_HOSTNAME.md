# Network name of the panel

## The automatic name

The panel picks its network name by itself:

    usp-<model>-<last 6 hex digits of the Wi-Fi MAC>

For example `usp-ultra-d85812` for a SmallTV-Ultra with the Wi-Fi MAC
`ec:64:c9:d8:58:12`. The name shows which device it is in the router's list
of devices, and the MAC part keeps two panels in one network apart.

| Build | Model word | Example |
|---|---|---|
| ESP8266 (SmallTV-Ultra, the first SmallTV, SDPro) | `ultra` | `usp-ultra-d85812` |
| JUZIPi SD PRO (SDC2) | `sdc2` | `usp-sdc2-d85812` |
| SmallTV ESP32-C2 | `c2` | `usp-c2-d85812` |
| NM-TV-154 | `nmtv` | `usp-nmtv-d85812` |
| SmallTV Pro | `pro` | `usp-pro-d85812` |

The ESP8266 build cannot tell the three ESP8266 devices apart, so all of them
are called `ultra`, after the tested and most common one.

The model word is set per build in `src/BoardTarget.h` (`FW_HOST_MODEL`).
The list of all model words is in `src/MiniHostname.h` (`kHostModels`); add a
new board in both places.

The same name is used for DHCP, mDNS (`http://<name>.local/`), the Host
header check of the web page, the boot screen and the status page. Only
Latin letters, digits and hyphens are used, at most 16 characters, well under
the limit of 31.

The setup hotspot keeps its name `USP-mini-Setup`: the QR code on the screen
and the install guides depend on it, and it is shown only while the panel has
no Wi-Fi.

## Which saved names are automatic

These saved names mean "use the automatic name":

- empty, or `usp-mini`;
- `usp-mini-` and 12 hex digits (the automatic name of 0.6.0);
- `usp-<model word>` or `usp-<model word>-` and 6 hex digits, for any model
  word in the list.

So a backup restored on another panel never copies the other panel's name.
Any other valid name was typed by hand and is kept as it is; such names must
be unique by the owner's choice. Invalid saved names (spaces, dots, letters
other than Latin, a hyphen at the start or end, longer than 31) fall back to
the automatic name. Nothing is written to the settings at boot.

If the Wi-Fi MAC cannot be read, the panel logs it and uses `usp-<model>`;
the name may then be shared with another panel of the same model.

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
