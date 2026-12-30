# USP Mini 0.6.0-rc5 · Host verification

This candidate contains 15 applications, 12 factory images and an Ultra loader.
Read history/RC4.md and history/RC2.md for the on-device checks, limitations and supported rollback paths.

## Check an extracted application offline

Open CHECK.html in a modern browser, select the physical board and features,
then select a file under app/. The page checks the local file using Web Crypto
and never contacts a server. If the browser blocks local Web Crypto, use Python
3.8+ from the extracted kit root. Example for the SDC2 without Shelly

    python3 tools/check_app.py --board sdc2 --variant sdc2-noshelly app/sdc2/usp-mini-0.6.0-rc5-sdc2-noshelly.bin

Use esp8266 for Ultra, sdc2 for JUZIPi SD PRO, c2 for CH340C, pro for SmallTV Pro
or nmtv for NM-TV-154. The full Shelly variant is the board ID alone. The other
variants append -noshelly or -nopower. Omitting --variant checks only the board.
The offline browser page covers RC5. The Python reference also includes RC1, RC2, RC3, RC4 and six
0.5.4 applications. A renamed file retains its original identity.

## Scope of the check

Trust the reference package independently. The catalog binds exact SHA-256 digests
to version, board, variant and the corresponding project layout. It does not sign
the image, identify a PCB, verify actual flash partitions or approve installation.
The Python tools read their own known_apps.json, never a manifest next to the BIN.
In a copy of the repository they also accept the published files: every version
folder in firmware/ with its SHA256SUMS. A new release needs no extra step.
Before an old folder is deleted, tools/keep_known_apps.py adds its files to
known_apps.json (see "Publishing a release" in BUILD.md).
A rebuild can have a different digest even with the same sources. Keep this RC frozen.
Review each new build independently before adding it to a new version of the catalog.

The optional ota_upload.py client requires requests and loguru. Its --check-only
mode contacts the panel for status without posting an image. It checks the reported
firmware and board. Different feature sets on the same supported board are allowed.
A test build made on your own computer is accepted only when you give its exact
SHA-256 with --sha256. Its board and features are read from the file, and the
version is not compared, because the file does not name it.
Other unlisted images, old panels without variant information, loaders, factory images and
experimental board uploads are refused even with --yes. After an upload the client
compares reported version and variant. This cannot prove which exact bytes booted.

## Hardware qualification still pending

Check physical board, display, backup, partition layout and recovery path first.
Test Ultra and SDC2 separately. Keep C2 CH340C, Pro and NM-TV-154 serial-only.
Record boot status, Wi-Fi, time, settings migration, rate selection, a real ticker
update, heap and TLS behavior, offline expiry and 24-hour stability per board.
See history/RC3.md for hardware qualification and the optional read-only observer.
