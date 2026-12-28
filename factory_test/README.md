# Round trip test: factory firmware, USP Mini, factory firmware

Checks on a real SmallTV Ultra what a new owner gets, without typing
anything:

1. **forward**: our loader is sent to the factory firmware. It must find the
   home Wi‑Fi that the factory firmware saved, download USP Mini and install
   it. USP Mini must join the same Wi‑Fi by itself, also after a restart.
2. **back**: a test program replaces USP Mini. The chip must hold no network
   any more. The program writes the storage of the factory firmware back and
   installs that firmware. It must join the Wi‑Fi by itself as well.

It is for people who develop USP Mini, not for owners of a panel. Only the
Ultra with the factory firmware **V9.0.50** is supported.

## Before you start

- **The panel loses the settings of USP Mini.** Save them first
  (**Export settings** on its page) if you need them.
- **Risk:** the test installs a firmware three times over Wi‑Fi. If the power
  goes off while one is copied, only a USB‑UART adapter helps.
- The panel must always get the same address: reserve it in the router.
- The factory firmware must be joined to the Wi‑Fi of your computer.
- `flash.bin`, `ReaderKey.h` and `reader.bin` hold your Wi‑Fi password.
  Never publish or commit them. Git ignores them in this folder and in the
  project folder.

You need Python 3.8+, PlatformIO and `pip install requests loguru littlefs-python`.

## Files, prepared once

| File | Where from |
|---|---|
| `loader.bin` | the loader under test: `pio run -e usp_mini_loader` |
| `Ultra-V9.0.50.bin` | the maker's folder [Ultra-V9.0.50](https://github.com/GeekMagicClock/smalltv-ultra/tree/main/Ultra-V9.0.50); its MD5 is checked |
| `flash.bin`, `flash.bin.sha256` | a full copy of the flash of **this** panel and its SHA‑256, see below. A copy that has changed since is refused |
| `reader.bin` | the test program, built after `flash.bin` exists |

**The copy, on a panel that still has its factory firmware.** The copy is
read by the same test program, so it is built twice. For the first build
make `factory_test/ReaderKey.h` by hand:

```
#define READER_KEY "any long random text"
#define READER_NAME ""
#define READER_PASSWORD ""
```

Build it, install it on the update page of the factory firmware
(`http://<address>/update`), save the flash, and put the factory firmware
back on the page of the test program:

```
pio run -c factory_test/platformio.ini -e factory_reader
python3 factory_test/circle.py copy <address> --copy flash.bin
```

**The final test program.** `prepare` takes the Wi‑Fi from the copy and
writes it with a new key into `ReaderKey.h`. The program needs it on the way
back, when neither the storage nor the chip holds the Wi‑Fi any more:

```
python3 factory_test/circle.py prepare --copy flash.bin
pio run -c factory_test/platformio.ini -e factory_reader
install -m 600 .pio/build_factory_test/factory_reader/firmware.bin reader.bin
```

Keep `ReaderKey.h` together with `reader.bin`: the key must be the same.

## The test

```
python3 factory_test/circle.py circle <address> --copy flash.bin \
    --factory Ultra-V9.0.50.bin --loader loader.bin --reader reader.bin
```

It takes about ten minutes, prints every step with its time and ends with
`PASSED` (exit code 0) or `FAILED` and the reason (exit code 1).

- The panel runs USP Mini now? Start with `back`, then run `circle`.
- To keep USP Mini on the panel at the end, run `forward` instead.
- All files are checked before anything is sent: the copy against its
  SHA‑256, the factory file by its MD5, and that the loader and the test
  program are not mixed up and fit the copy and the key.

**A firmware that is not released yet.** The loader installs the version of
`firmware/latest.json` in the branch `main`, and only 0.6.2 and later take
the Wi‑Fi over. To test another one, put a folder with its file and a
`latest.json` into a branch and build the loader for that folder:

```
PLATFORMIO_BUILD_FLAGS='-D LOADER_FOLDER=\"https://raw.githubusercontent.com/<owner>/<repository>/<branch>/<folder>/\"' \
    pio run -e usp_mini_loader
```

Never publish such a loader.

## When it stops

| Message | What to do |
|---|---|
| `Not seen within 600 s: USP Mini joined …` | Look at the screen. **USP-mini-Loader**: the loader did not find the Wi‑Fi or could not download; it shows the reason. **USP-mini-Setup**: USP Mini did not get the Wi‑Fi. Join the panel by hand, then run `back` |
| `USP Mini left a network in the chip` | The test failed, but the factory firmware is back |
| Any other message during `back` | Run `back` again: it goes on from the test program. The factory firmware is sent only after the storage is the same as in the copy |
| The test program shows **USP-mini-Loader** | It could not join the Wi‑Fi. Join that network with a phone and enter the Wi‑Fi on `http://192.168.4.1` |

## Tests of the test

`tests/test_factory_circle.py` runs the whole way and the failures above
against a made-up panel, without a real one.
