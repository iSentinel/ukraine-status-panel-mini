# Per-board update metadata: offline model

The existing firmware/latest.json remains unchanged. A future board-specific
endpoint can carry only three standard variants (plus esp8266-full on the
legacy board). The model includes schema, purpose, board, version, filenames,
sizes and SHA-256 placeholders. It is intentionally non-installable and
does not create release files or enable an update.

The 1536-byte body target leaves 512 bytes relative to the existing
2048-byte initial RX setting. This is a serialized JSON body budget, not a
measurement of TLS record, HTTP header, ArduinoJson heap or stack use.
The worst permitted version string and maximum allowed image sizes are
included in the model. Zero digest strings are placeholders, never evidence
of genuine firmware.

Future production protocol must distinguish the model from a signed release,
reject wrong board and unsupported schema, authenticate the exact manifest
and its image hash, keep legacy URLs/aliases, and separate notification from
installation authorization. Define canonical encoding and key rotation before
implementing signature validation. Do not expose an automatic fallback to an
unverified manifest. Hardware measurements on ESP8266 and SDC2 remain required.

This work is kept on a separate branch so the running Stage 8 pinned source
and its receipts do not change.
