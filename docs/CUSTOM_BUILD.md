# A firmware with your own set of features

You choose the board and the features, and get one file for your panel.
Without the features you do not use the panel has more free memory, and
there is room for others.

Alerts, Wi-Fi, clock, weather, settings, updates and the rescue mode are in
every build.

## Before you start

- The panel must already run Ukraine Status Panel Mini. The first
  installation is done with a ready-made file ([README](../README_EN.md)).
  The boards with an ESP32 (`sdc2`, `c2`, `nmtv`, `pro`) take a file of your
  own from version 0.7.0 on: an older version refuses it.
- Save a copy of the settings: System tab, "Settings backup". A build of
  your own keeps the settings of the features it does not have, and a later
  build with them finds them again. They are not on its page and not in its
  backup copy; "Factory reset" erases them. The ready-made builds keep only
  the settings of their own features.
- Only the ready-made builds are tested on real panels. A set of your own is
  built and its size is checked, nothing more.

## In the browser, without programs

For people who may write to the repository; everybody else first makes an
own copy with the button "Fork" and allows Actions in it.

1. GitHub, **Actions**, **Build your own firmware**, **Run workflow**.
2. Pick the panel (`ultra` is the SmallTV Ultra), clear the boxes of the
   features you do not need, press **Run workflow**.
3. After 5 to 40 minutes open the finished run. Under **Artifacts** is a ZIP
   file; unpack it.
4. Upload `firmware.bin` on the page of the panel: System tab, "Or upload a
   file".

A run that ends with "Too large by ... bytes" needs one more feature left
out.

## On your computer

```
pip install loguru platformio zopfli
python3 tools/build_custom.py --list
python3 tools/build_custom.py --board ultra --without fuel,crypto
```

The result is in `dist/ultra-custom/`: the file, its checksum and
`build.json` with the features and sizes. `--show` prints the set without
building, `--with voltage` adds a feature that the ready-made build of a
board does not have, `--help` explains the rest.

Upload `firmware.bin` on the page of the panel, or for `ultra` and `sdc2`
with

```
python3 tools/ota_upload.py --host PANEL --image dist/ultra-custom/firmware.bin --sha256 SHA256
```

(`SHA256` from `build.json`; needs `pip install requests`).

A feature that cannot work without a left out one is left out too: without
the outage schedule (`power`) there is no Shelly voltage screen.

## Updates

The panel calls itself `<board>-custom` (Status tab, `variant` in
`/api/status`). No update list has this name, so the usual update never
replaces your build by itself. For a new version build the file again. To go
back, the System tab offers the ready-made builds of your board as "Another
build".

## What a feature costs

The table for the Ultra and the SDC2: [FEATURE_SIZES.md](FEATURE_SIZES.md).

```
python3 tools/feature_sizes.py --board ultra --output sizes.md
```

builds the firmware once without each feature and writes a table with the
bytes saved. The workflow **Build without each feature** does the same once a
week and shows that every feature can be left out. The numbers must not be
added up, because features share code.

Tests: `tests/test_build_custom.py`. A new feature needs its line in
`tools/feature_list.py` and its box in `.github/workflows/custom.yml`; the
test fails until both are there.
