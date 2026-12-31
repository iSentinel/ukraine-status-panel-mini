# Parts of the settings page for one feature

The settings page (`src/webui.html`) is stored in the firmware, compressed.
The settings of every feature take flash, also in a build that has the
feature turned off with its flag. To leave them out, a part of the page
that belongs to one feature is marked with the feature's flag. A build
that sets this flag to 0 gets a page without that part.

## What a build gets

| Build | Page |
| --- | --- |
| Sets no marked flag to 0 and sets `-D USP_MINI_AIDA64=1`, `-D USP_MINI_ALERT_MAP=1` and `-D USP_MINI_ALERT_RELAY=1` | `src/webui.h`, the page with every part |
| Sets one or more marked flags to 0, for example `-D USP_MINI_FUEL=0` in `platformio.ini`, or does not set `USP_MINI_AIDA64`, `USP_MINI_ALERT_MAP` or `USP_MINI_ALERT_RELAY` | A page without those parts, made while the firmware is built |

Only an explicit 0 in the build flags turns a part off. A flag the build
does not set keeps its part, even when its default in the code is 0.
The exceptions are `USP_MINI_AIDA64`, `USP_MINI_ALERT_MAP` and
`USP_MINI_ALERT_RELAY`: their parts are left out unless the build sets the
flag to 1 (`flags_off()` in `tools/gzip_webui.py`). Every panel build sets
them.

Do not take a flag away with `build_unflags`: real builds left the
define in place both for `-D USP_MINI_FUEL=0` and for `-D USP_MINI_FUEL`,
so `tools/page_builds.py` refuses a variant that does it. Put the flags
that several variants share in a section of their own (for example
`[usp_mini_nmtv_flags]`) and give each variant only the flags it needs.
A flag in `build_src_flags` counts too. A page flag set twice to
different values stops the build.

While the firmware is built, `extra_script.py` reads the flags of the
build. When a marked flag is 0, it writes the smaller page to
`.pio/build/<variant>/webui/webui_cut.h` and compiles only
`src/WebPortal.cpp` with `USP_WEBUI_CUT=1`, so that file serves this page.
The build log then has a line such as `Settings page without USP_MINI_SHELLY`.
The page is made again on every build, so an edit of the page, of a file
it includes or of the flags is never missed; a build with nothing off
removes an old `webui_cut.h`.

Which page each variant gets: `python3 tools/page_builds.py --list`.

## Marked parts

| Flag | Part of the page |
| --- | --- |
| `USP_MINI_FUEL` | Fuel prices card with the generator cost calculator (Rates tab), their styles and code, the fuel status text and the four-chain limit |
| `USP_MINI_FUEL_AVERAGE` | The row "Average" of the fuel card and its source line (two small parts inside the fuel card: every build without the fuel card sets this flag to 0 too) |
| `USP_MINI_CURRENCY` | Exchange rates card (Rates tab) and its code. "Save rates" then sends the stored source and currencies back |
| `USP_MINI_CRYPTO` | Crypto card with its list of coins (Rates tab), its style and its code. "Save rates" then sends the stored coins back |
| `USP_MINI_AIDA64` | The AIDA64 tab with its button and code, and the PC readings on Status. Left out unless the build sets the flag to 1. The row "PC sensors (AIDA64)" of the screen order stays, hidden, as the "Home server" row does |
| `USP_MINI_ALERT_MAP` | The hint under the screen order that explains the alert map and names the source of its shapes, the choice of its views and threat signs, and the map on the alert card of the Status tab. Left out unless the build sets the flag to 1. The row "Alert map" of the screen order stays, hidden |
| `USP_MINI_ALERT_RELAY` | The card "Own alert server" of the Alerts tab with its code, and its line on Status. Left out unless the build sets the flag to 1 |
| `USP_MINI_MQTT` | MQTT tab with its button and code (saves 1 700 B) |
| `USP_MINI_MQTT_WIDGETS` | The field "Topic for the Home server screen" of the MQTT tab and its hint (issue 108); its two lines of code stay and work without it. A part between two MQTT parts: every build without MQTT or without the Home server screen sets this flag to 0 too |
| `USP_MINI_SHELLY` | Voltage (Shelly) card (Power tab) and its two translations; the check box of the Shelly dot in the "Status dots" card |
| `USP_MINI_HISTORY` | Event history card (Status tab), its code and the line about failed writes (docs/EVENT_HISTORY.md). No build sets it to 0 now |
| `USP_MINI_POWER_STATS` | Power statistics card (Power tab), its style and code. It counts from the event history, so a page without `USP_MINI_HISTORY` leaves it out too. No build sets it to 0 now |
| `USP_MINI_HOME_DIAG` | Shelly and SvitloBot diagnostics in the Device card and its health line (PR 71) |
| `USP_MINI_SPORTS` | The cards "Sport and events" and "Events and reminders" (Screens tab): the views of the sports screen, the football competition and the owner's events. Their code stays and works without the cards |
| `USP_MINI_MEDS` | The card "Medicines" with its code, and "My medicines" in the card "Sport and events" ([MEDICINES.md](MEDICINES.md)). A page without `USP_MINI_SPORTS` leaves it out too. Its styles stay |
| `USP_MINI_WORLD_CLOCK` | World clock card (Clock tab), its style and the code that builds its four clocks |
| `USP_MINI_OWN_SCREENS` | The card "Own screens" with its editor and preview, and the two rows it adds to the screen order (Screens tab; saves about 3 900 B) |
| `USP_MINI_SMART_ROTATION` | Own seconds beside each screen of the screen order, the pinned screen and the events (Screens tab; saves about 1 400 B). A page without the Power part hides the events and sends the stored choice back |
| `USP_MINI_THEMES` | The list of colour themes (Screens tab; saves about 360 B) |
| `USP_MINI_TIMER` | The timer card (Screens tab) and its code |
| `USP_MINI_SAVING` | Energy saving card (Brightness tab) and its code |
| `USP_MINI_WIDGETS` | The code that shows the "Home server" row of the screen order and its "show now" name; the row itself stays, hidden (PR 77) |
| `USP_MINI_POWER_TOTALS` | Hint about today's power totals under the Power screen layout (Power tab) and the line of code that shows it |
| `USP_MINI_POWER` | Power and SvitloBot tabs with their buttons and code, the "power group" row of the first steps, the power operator lookup of the place search and their translations (the NoPower builds) |

Some parts work only together with the outage schedule: the Shelly card,
the hint about today's totals, the home diagnostics and the power
statistics. A page without
`USP_MINI_POWER` leaves them out too, also when the build does not set
their flags to 0 (`needs` in `tools/feature_list.py`; a firmware without
the schedule has none of them). This is how the Shelly and totals parts
can sit inside the Power tab: the Power part is marked around them, and
they are never left on the page without it.

On a page without the Power tab, "Save settings" sends none of the power
keys (`miniPower`, `miniPowerLayout`, `miniPowerLargeCells`,
`miniPowerShowProgress`, `miniPowerShowNote`, `miniSvitlobot`), so the
panel keeps what it stored. A NoPower firmware stores the operator, the
group and the screen look as before, so they are back after an update to
a build with the schedule.

On a page without the currency card and the crypto card the "Save rates"
button is hidden; without the fuel card too, the whole Rates tab is hidden
(`tests/rates_parts.cjs`).

The rows of the screen order stay on every page: the page hides them when
the panel does not report the feature, and the saved order keeps them.

In a build with `-D USP_MINI_SPORTS=0` (docs/SPORTS.md) the row of the
screen order is hidden, "Save settings" sends back the stored bit 4096 and
the stored place of screen 12 (`tests/page_parts.cjs`), and without the
card no `miniSports` and no `miniEvents` is sent, so the panel keeps what it has.

Bytes of compressed page saved (gzip, page of 17.12.2026, with the
generator cost calculator):

| Flags at 0 | Saved |
| --- | --- |
| `USP_MINI_SHELLY` | 549 B |
| `USP_MINI_FUEL` | 2 369 B |
| `USP_MINI_WORLD_CLOCK` | 459 B |
| `USP_MINI_WIDGETS` | 20 B |
| `USP_MINI_MQTT_WIDGETS` | 445 B (page of 18.12.2026) |
| `USP_MINI_POWER_TOTALS` | 199 B (measured later, with that hint) |
| `USP_MINI_HISTORY` | 2 603 B (page of 24.12.2026) |
| `USP_MINI_POWER_STATS` | 1 499 B (page of 24.12.2026) |
| `USP_MINI_FUEL`, `USP_MINI_SHELLY` | 2 927 B |
| all three | 3 415 B |

Measured on 18.12.2026 (page with the Power part marked):

| Page of | Before | After | Saved |
| --- | ---: | ---: | ---: |
| NoPower builds of ESP8266, SDC2, C2 and Pro | 68 866 B | 64 333 B | 4 533 B |
| NoPower build of NM-TV-154 (with the functions it had then) | 65 945 B | 61 722 B | 4 223 B |
| Full page and builds with the schedule | | | grows by 51–56 B (code that keeps the stored power look when the Power card is cut) |

To see the number for any set of flags without building the firmware:

```
python3 tools/gzip_webui.py --off USP_MINI_FUEL --off USP_MINI_SHELLY
```

## How to mark a part for a new flag

1. Put a line before the part and a line after it, in the comment style of
   the place. Each marker is a line of its own:

   ```
   <!--@if USP_MINI_MQTT-->      in HTML
   <!--@endif-->

   //@if USP_MINI_MQTT           in a <script> block (also the I18N table)
   //@endif

   /*@if USP_MINI_MQTT*/         in the <style> block
   /*@endif*/
   ```

   A part cannot be inside another part. A wrong marking stops
   `python3 tools/gzip_webui.py` with the line number.

2. Code that stays on every page must work when the part is missing:
   - `$('id')` gives `null` for a removed element; `gv`, `gc`, `sv`, `sc`
     and `featureShown` already accept that.
   - A function that reads the settings of the part for "Save settings"
     returns `undefined` when its first field is missing. The key is then
     not sent (`JSON.stringify` leaves it out), and the panel keeps the
     stored value. This matters for a later build that has the feature
     again. Example: `shellySettings()`.
   - A screen switch inside the part is read with `screenBit(id, bit)`,
     which keeps the stored bit when the switch is missing.
   - Mark only code that nothing outside the part calls, or guard the
     call with the same flag.

3. Run `python3 tools/gzip_webui.py` (writes `src/webui.h`, the full page).
   Have `zopfli` installed (`pip install zopfli`), as CI does: without it
   the page is packed with zlib and is about 3 KB larger.

4. Add the feature to `tools/feature_list.py`, with the features it needs.
   Add the flag to the table above and to `FLAGS` in
   `tests/test_page_parts.py`. If the part has settings, add it to
   `PARTS` in `tests/page_parts.cjs`: the test checks that the stored value
   is sent back on the full page and not sent at all on the cut page.

5. A browser test that checks the feature itself gets a line
   `// Needs: USP_MINI_MQTT`; it is skipped on a page without that part.

6. Run the browser tests on the page of every build (CI does the same):

   ```
   python3 tools/run_web_tests.py --each-build
   ```

   This runs them on the full page and on the page of every distinct set
   of flags at 0 in `platformio.ini`. `--off FLAG` or `--off-all` test one
   chosen page.

## Checks

- `tests/test_page_parts.py`: which lines stay and go, wrong markings,
  reading the flags of a build and of each variant, a smaller header for
  each flag, the page made again after an edit and an old one removed,
  and the check of the page inside an image.
- `tests/page_parts.cjs`: "Save settings" sends the stored values back,
  or leaves out the keys of parts that are cut, and keeps the stored
  screen switches, screen order, power layout and SvitloBot settings.
- `tools/run_web_tests.py --each-build` (CI job "Web page tests"): every
  browser test on the page of every build; a page where no test ran fails.
- `tools/page_builds.py --check <variant>` (CI job "Build", every variant
  but the loader): the image holds exactly the page of that variant.
- CI job "Build", variant `usp_mini_release_noshelly`: the page is edited
  and the same build folder is built again; `WebPortal.cpp` must be
  compiled again and the new page must be inside the image. An edit of
  an included file only, and a change of the flags in the same build
  folder, are checked by `tests/test_page_parts.py` but not yet by a real
  incremental build (follow-up).
- The flash change of each variant is the one CI measures in its compare
  step; the 8 KB free-flash gate is unchanged.
