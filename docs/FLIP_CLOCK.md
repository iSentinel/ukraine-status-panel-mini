# Flip cards on the clock screen

The large clock can stand on split cards, as on a split-flap clock. The
cards do not move: the digits change at once.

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
and need no memory of their own between two drawings. Tests:
`tests/test_flip_clock.cpp` (places and contrast) and the `clock-flip` cases
of `tests/screen_cases.cpp` (pictures).
