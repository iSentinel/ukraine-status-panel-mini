# User-defined rotation on USP Mini

Open Screens, move a row with the up or down button, then use Save
settings. Reset order restores the default sequence in the form. Save
to apply it. The reset does not change which screens are enabled or how
many seconds each stays on screen.

The default sequence is Clock, World clock, Weather, Weather of the second place,
Power, Currency, Crypto,
the optional active alert, Shelly voltage, SvitloBot status, Fuel
prices and Formula 1.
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
[0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 12]. IDs are bit positions, including 7
for the temporary alert slot, 9 for the fuel screen, 10 for the weather
screen of the second place, 11 for the world clock screen and 12 for the
Formula 1 screen. ID 2 remains retired.
The order is independent of clock.miniScreens. Older settings start in
the new default order. An array of eight entries, saved before the fuel
screen existed, is accepted: the fuel screen goes to the end. An array
of eight or nine entries, saved before the second weather screen existed,
is accepted too: that screen goes right after the weather screen. An
array of eight, nine or ten entries, saved before the world clock screen
existed, is accepted as well: that screen goes right after the clock
screen. An array of eight to eleven entries, saved before the Formula 1
screen existed, is accepted too: that screen goes to the end. An older
array may only lack these newest screens.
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
