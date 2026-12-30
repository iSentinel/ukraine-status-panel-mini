# Flip cards on the clock screen

The large clock can stand on split cards, as on a split-flap clock. At a new
minute a card turns: its upper half folds down, then the lower half with the
new digits opens. This takes about a third of a second.

## Switch it on

Open the settings page, tab **Clock**, and pick **Look of the clock: Flip
cards**, then save. **Plain digits** brings the usual clock back. A new panel
and a panel after an update have plain digits.

## What it looks like

| Time format | Without a second clock | With a second clock |
| --- | --- | --- |
| HH:MM | two large cards | two smaller cards |
| HH:MM:SS | three cards | three cards |
| HH:MM and compact seconds | two large cards, the seconds under them | two cards, the seconds to the right |

- The setting **Compact seconds** (upper or lower right) is for plain digits
  only: on the cards the compact seconds have their own place.
- Only a card whose digits change turns. The seconds change at once.
- An alert ends the turn and takes the screen at once. Just before an alert
  check, and after a pause or a change of the clock, the digits change
  without a turn.
- The own colours of the hours, minutes and seconds work on the cards too. A
  colour that is hard to read on a card is not used. The cards have no colon.
- The colour of the cards follows the background, so the cards suit every
  theme and the colour of an alert.
- The city name, the date, the weather, the second clock and the alert line
  stay where they are. An alert takes the screen as before.

## For developers

The setting is `clock.miniClockFace`: 0 for plain digits, 1 for flip cards. An
unknown number is not taken. An older firmware ignores the setting.

The places of the cards are in `src/MiniFlipClock.h`, the drawing is
`flipFace()` in `src/MiniMode.cpp`. The cards use the fonts of the usual clock
and keep no picture in memory. A turn has six pictures, 60 ms each
(`FlipMotion`, `smoothFlip()` in `src/MiniSmoothText.cpp`). Nothing waits for
them: a busy panel leaves pictures out, and the turn still ends in time. Tests:
`tests/test_flip_clock.cpp` (places, contrast and the order of the pictures),
`checkFlipTurn()` in `tests/screen_cases.cpp` (the turn on the screen) and the `clock-flip` cases
of `tests/screen_cases.cpp` (pictures).
