# Clock face study for USP Mini

Open [index.html](index.html) locally with renderer.js beside it. No build, account, HTTP server or network is needed. The controls are in Russian. The display text can be Ukrainian, Russian or English. The demo starts in Kyiv on 30 December 2026 at 10:37:57, three seconds before the first flip. The live button uses the system clock. Picking a date or moving by one minute pauses the clock.

The IP address, dots and footer are simulated. The test alert is a layout check only. The gallery sends nothing to a panel. Browser fonts and colours approximate the design. Production behaviour still comes from [MiniMode.cpp](../../src/MiniMode.cpp).

## What to compare

| Face | Design choice | Suggested device update |
| --- | --- | --- |
| Flip | Split cards with a hinge, separate seconds ruler | Only a changed card. Skip intermediate frames on a busy loop |
| Sun | Local rise and set, progress along the daylight arc | Move the marker once a minute. Use a fixed night symbol |
| Words | Exact minute, quarter hours and half hours in three languages | Flash text tokens, format once a minute |
| Chronometer | Analogue hands and separate calendar | Restore only intersecting dial marks when moving hands |
| Matrix | Five by seven dot cells and six ten-second blocks | Replace changed cells only |
| Orbits | Hour, minute, second from outside in | Update affected segments only. Test last-to-first wrap |
| Poster | Hours over minutes, contrast calendar rail | Change one numeric field at a time |
| Two cities | Local date difference and daylight in each zone | Reuse the second clock. Omit its sun badge without coordinates |
| Night | Warm seven-segment numerals, fixed colon | Minute only. Respect the user's brightness schedule |

Use +1 minute to inspect 09:59 and 23:59. The solar controls select sunrise and sunset. Tromsø demonstrates the two polar cases in June and December. Change the second city to test date rollover. The gallery uses IANA time zones provided by the browser. For an ambiguous wall time it picks the first occurrence. A missing wall time advances by the DST gap. Solar events use the offset at the selected instant, as on the panel. A crescent is a night icon, not a moon phase.

## Integration notes for a future firmware PR

- Keep the existing clock as the default. Offer one optional face on the Time page. Leave stored clock format, calendar, colour and second-city settings intact when switching faces. An unknown or omitted face falls back to the current layout.
- Follow [MiniTimeHeaderLayout.h](../../src/MiniTimeHeaderLayout.h). The demo clips clock art to x=4..235 and y=22..196 in device mode. Keep the IP and update mark, status dots, four-pixel frame, footer from y=200, alert takeover and New Year handling under existing firmware control. The gallery's clean mode is a viewing aid.
- Select the face once for both drawTime and drawTimeParts. Guard the old drawClockDate weather invalidation and drawSecondClock paths as well as timeFace. Otherwise a weather update can overwrite the lower portion of a custom face. Switching back must force a repaint. Invalidate on time sync loss and recovery, settings, date, location and offset changes.
- Use [clockSunToday](../../src/Clock.cpp) even when automatic brightness is off. It reuses sunCacheGet. If the place is absent, keep a digital clock with unavailable sun values. If time is unknown, show dashes. Handle both polar flags before dividing. For a normal day use minutes since rise modulo 1440 divided by day length modulo 1440, guard zero length and hide the marker outside the interval. The arc describes elapsed daylight, not astronomical altitude.
- Use the existing smooth digits and translated glyphs. Budget for the longest strings, especially Ukrainian apostrophes, before deciding on fonts. The browser flip takes 420 ms. A board should advance from a timestamp without sleeping or waiting in the loop. On alert, time jump or screen change, cancel the animation and invalidate the old rectangle.
- Start with solar and night on the [Ultra and SDC2 variants](../../docs/FIRMWARE_MATRIX.md). The design requires no additional weather request, location transfer, task, TLS connection or stored raster theme. A separate 240 × 240 RGB565 buffer would consume 115,200 bytes. Reuse drawing primitives instead. Check incremental writes, loop latency, web responsiveness, stack, heap and OTA space against the same base. Keep the existing slot gates. See [the earlier resource review](../../docs/upstream-smalltv-3.19-review.md).
- For [HW-XL-03](../../ROADMAP.md#future-enclosed-display-platforms-hw-xl-2026-12-25) test 2× geometry on 480 × 480 and recompute font metrics. A bar or portrait display needs its own layout. This study makes no new board support claim.

## Reproduce

From the repository root run `node tools/clock_faces/check.cjs` with Node.js and g++. The check tests all 1,440 minutes in three languages, edge cases and the sun model against the actual C++ implementation for 11 cities throughout 2026. JS uses double precision, the panel uses floats. Allow one minute of rounding with identical polar classification.

Run `node tests/clock_faces.cjs` with the repository's Playwright installation for the offline Chromium smoke test. The web suite picks it up automatically on the default page. Firmware build flags do not change this standalone tool.

For a future port, compare real panel rendering with the [screen simulator](../../docs/SCREEN_SIMULATOR.md) using both languages with Cyrillic, English, the largest place label, unavailable time, a stale weather update, an active and cleared alert, a second clock, a time zone change and the holiday override.
