# USP Mini 0.6.0-rc1 · Host verification

The 28 binary payloads in this kit are byte-identical to the original RC1.
No new firmware was flashed. The panel's own upload page is unchanged.

## Check an extracted application offline

Open CHECK.html in a modern browser, select the physical board and features,
then select a file under app/. The page checks the local file using Web Crypto
and never contacts a server. If the browser blocks local Web Crypto, use Python
3.8+ from the extracted kit root. Example for the SDC2 without Shelly

    python3 tools/check_app.py --board sdc2 --variant sdc2-noshelly app/sdc2/usp-mini-0.6.0-rc1-sdc2-noshelly.bin

Use esp8266 for Ultra, sdc2 for JUZIPi SD PRO, c2 for CH340C, pro for SmallTV Pro
or nmtv for NM-TV-154. The full Shelly variant is the board ID alone. The other
variants append -noshelly or -nopower. Omitting --variant checks only the board.
The offline browser page covers RC1. The Python reference also includes six
0.5.4 applications. A renamed file retains its original identity.

## Scope of the check

Trust the reference package independently. The catalog binds exact SHA-256 digests
to version, board, variant and the corresponding project layout. It does not sign
the image, identify a PCB, verify actual flash partitions or approve installation.
The Python tools read their own known_apps.json, never a manifest next to the BIN.
A rebuild can have a different digest even with the same sources. Keep this RC frozen.
Review each new build independently before adding it to a new version of the catalog.

The optional ota_upload.py client requires requests and loguru. Its --check-only
mode contacts the panel for status without posting an image. It checks the reported
firmware and board. Different feature sets on the same supported board are allowed.
Unlisted images, old panels without variant information, loaders, factory images and
experimental board uploads are refused even with --yes. After an upload the client
compares reported version and variant. This cannot prove which exact bytes booted.

## Hardware qualification still pending

Check physical board, display, backup, partition layout and recovery path first.
Test Ultra and SDC2 separately. Keep C2 CH340C, Pro and NM-TV-154 serial-only.
Record boot status, Wi-Fi, time, settings migration, rate selection, a real ticker
update, heap and TLS behavior, offline expiry and 24-hour stability per board.
The next firmware revision needs embedded board and layout metadata checked by
the device before accepting an upload. A host check cannot protect direct Web OTA.
