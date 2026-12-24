# User-defined rotation on USP Mini

Open Screens, move a row with the up or down button, then use Save
settings. Reset order restores the default sequence in the form. Save
to apply it. The reset does not change which screens are enabled or how
many seconds each stays on screen.

The default sequence is Clock, World clock, Weather, Weather of the second place,
Power, Currency, Crypto,
the optional active alert, Shelly voltage, SvitloBot status, Fuel
prices, Diagnostics, Formula 1, Home server values, PC sensors and the
Alert map.
Use the two rate links to edit their selections in Rates. The separate
Rates save updates the rate configuration and screen bits only. Use
the regular Save settings button for changes to the order.

Disabled screens keep their positions. Screens unavailable on a board
are hidden. The ordinary alert slot appears in the editor only when
alerts and rotation for alerts are enabled and priority is off. At run
time it joins the rotation only while an alert is active. Priority
alerts still take over immediately. If no normal page can be displayed,
the clock is used.

## Persistence

The optional clock.miniScreenOrder array is a permutation of
[0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15, 2, 14]. IDs are bit positions, including 7
for the temporary alert slot, 9 for the fuel screen, 10 for the weather
screen of the second place, 11 for the world clock screen, 12 for the
Formula 1 screen, 13 for the diagnostics screen and 15 for the home server
screen. ID 2 is the PC sensors screen (AIDA64) and ID 14 the alert map
(`docs/ALERT_MAP.md`).
The order is independent of clock.miniScreens. Older settings start in
the new default order. An array saved by older firmware, or by a test
build that had only some of the newer screens, is accepted too: it must
hold the first eight screens and may lack any of the newer ones, which
are put in like this (table `kAddedScreens` in `src/MiniScreenOrder.h`):
the fuel screen goes to the end, the second weather screen right after
the weather screen, the world clock screen right after the clock screen,
then the diagnostics, Formula 1, home server, PC sensors and alert map
screens go to the end. A firmware from before one of these screens does
not know its number: it refuses such an order and uses its default one.
A partial edit without the field preserves the current order.
Malformed orders are rejected on Web save and import. Each slot takes
four bits in memory. All sixteen slots of the 64-bit number are used now:
one more screen needs a wider number and wider screen bits. Changing the order restarts at the first enabled
screen. The touch actions Next and First use this same sequence.

## Verification

Host tests exercise every permutation, JSON conversion, malformed
orders, touch, priority and changes to the transient alert. The offline
Chromium test exercises mobile and desktop layouts, reordering across
hidden slots, restoring defaults, rates-only saves and reload. A physical
power-cycle test is still pending. Do not combine observations from
different firmware versions into one soak.
