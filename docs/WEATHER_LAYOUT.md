# Weather, clock and rates settings

The Weather tab has four parts, top to bottom:

1. Place search: the second search language, shared by both cities.
2. City 1 (main) and City 2: the same controls for both. A switch for the
   city's weather screen, search by name, postal code or GeoNames ID
   ("Look up ID"), and the name and coordinates, which can also be typed
   by hand for setup without internet. City 1 is also the place of the
   sunrise, sunset and brightness by the sun, even with its weather
   screen off. A panel still on a city of the old built-in list shows its
   name in the empty "Place name" field and in the line above the search.
3. Two cities on the panel: the layout list with a picture of each layout.
   When a shared screen cannot be used (city 2 empty or a screen switched
   off), the page says why, and city 2 keeps its own row in the rotation.
4. Weather screen: forecast length, lines and air quality.
   The forecast has 2, 3 or 5 days, today included, for both cities. All
   the days stand on the weather screen at once, in cards of equal width.

Picking city 1 sets only the time zone, and only when "Also set the time
zone from this place" is ticked. Alerts and the power schedule never change
by themselves: a button offers it. For a place in Ukraine it sets the alert
region and power operator; for a place elsewhere (with alerts or the power
screen on) it switches them off. The button forgets its place when another
place is picked, the place fields are edited or the settings are read again,
so a slow answer for an old place changes nothing.

The rotation list on the Screens tab has check boxes for both weather
screens; they are the same switches as on the Weather tab.

Place names are shown with only the first letter of each word capital:
the built-in city list is stored that way ("Київ"), and the Clock tab shows
a clock name saved all in capitals or all in small letters as "Нью-Йорк"
and stores it so on the next save. This also changes a name typed that way
on purpose. A name that mixes capital and small letters is kept as typed.

Existing built-in city numbers and custom locations are preserved. Clock
owns the time zone, clock format, second clock, world clocks and clock
colours. Rates owns currency, crypto and fuel settings; its two scoped save
buttons update only their corresponding group. Screens keeps the rotation
order, preview actions, timing and global background.

## Weather layout

The optional clock.miniWeatherLayout setting defaults to 0:
- 0: separate weather screens, unchanged behaviour.
- 1: two compact current-weather blocks on one screen.
- 2: primary city with compact details, sunrise/sunset, optional air quality
  and high/low forecast; secondary city with name, icon and temperature.

Combined layouts apply only when both configured weather screens are enabled.
The saved screen bits and order are kept; the separate second-weather rotation
entry is suppressed at runtime. With one city disabled/unconfigured, the
remaining enabled city uses its normal screen. No additional forecast jobs,
buffers, provider or polling cadence are introduced. Alert footer and frame
remain shared. Each city independently shows unavailable/stale data.

## Validation and release gates

- Compile all variants and retain at least 8192 bytes free in the app slot.
- Test old settings, invalid layout, manual coordinates, enable/disable and
  all three layout selections, save/import/reboot; verify the rotation IDs
  and unaffected non-weather pages.
- Check the three layouts on 240x240 Ultra and SDC2, including long city
  names, negative temperatures, unavailable/stale values, active alert footer
  and frame, forecast lengths and all languages.
- Measure continuation stack and heap on ESP8266 (issue #57), network freshness,
  and second-location request interval (PR #55). No device PASS claimed yet.
- Existing dev1 files/manifests remain immutable. A subsequent test version
  must be built from the actual integrated source with a distinct suffix.
