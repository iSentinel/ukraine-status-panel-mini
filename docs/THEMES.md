# Colour themes

Settings page, **Screens** tab, **Screen colours**. The choice works for
every screen at once, after "Save settings".

| Number | Theme | Looks like |
| ---: | --- | --- |
| 0 | Usual | dark blue, as before the themes |
| 1 | High contrast | white on black |
| 2 | Blue and yellow | deep blue, yellow titles |
| 3 | Forest | dark green |
| 4 | Warm | dark brown, amber titles, little blue light for the evening |

A theme changes the texts, the background, the cards, the titles and the
notes. These colours are the same in every theme:

- **alerts:** a screen coloured by an alert, the alert screen and its test
  always have the usual theme;
- green, yellow and red states, the outage plan, the alert map, the
  weather pictures and the New Year look.

"Own background colour" and the own colours of the clock are used on top
of the theme.

The setting is `clock.miniTheme`, a number of the table. An unknown number
is refused. Older firmware ignores it. A build with
`-D USP_MINI_THEMES=0` has only the usual theme and does not keep the
setting.

How to add a theme: see the top of `src/MiniTheme.h`.
`tests/test_theme.cpp` checks the contrast of its texts,
`tests/screen_cases.cpp` draws the pictures in `tests/screens/theme-*.png`.
