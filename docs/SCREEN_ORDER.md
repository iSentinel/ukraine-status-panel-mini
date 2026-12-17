# User-defined rotation on USP Mini

Open Screens, move a row with the up or down button, then use Save
settings. Reset order restores the default sequence in the form. Save
to apply it. The reset does not change which screens are enabled or how
many seconds each stays on screen.

The default sequence is Clock, World clock, Weather, Weather of the second place,
Power, Currency, Crypto,
the optional active alert, Shelly voltage, SvitloBot status, Fuel
prices and Home server values.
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
[0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 15]. IDs are bit positions, including 7
for the temporary alert slot, 9 for the fuel screen, 10 for the weather
screen of the second place, 11 for the world clock screen and 15 for the
home server screen. ID 2 remains retired; IDs 12 to 14 are kept for
screens being made in other tasks.
The order is independent of clock.miniScreens. Older settings start in
the new default order. An older array may only lack the newest screens,
in the order they were added (kAddedScreens in src/MiniScreenOrder.h):
the fuel screen goes to the end, the second weather screen right after
the weather screen, the world clock screen right after the clock screen,
and the home server screen to the end. So arrays of eight to eleven
entries, saved by older firmware, are accepted. A new screen adds one row
to that table. Firmware older than the home server screen does not
accept the array of twelve entries and starts in its own default order
after a downgrade.
A partial edit without the field preserves the current order.
Malformed orders are rejected on Web save and import. Each slot takes
four bits in memory (twelve slots: a 64-bit number). Changing the order restarts at the first enabled
screen. The touch actions Next and First use this same sequence.

## Verification

Host tests exercise every permutation, JSON conversion, malformed
orders, touch, priority and changes to the transient alert. The offline
Chromium test exercises mobile and desktop layouts, reordering across
hidden slots, restoring defaults, rates-only saves and reload. A physical
power-cycle test is still pending. Do not combine observations from
different firmware versions into one soak.
