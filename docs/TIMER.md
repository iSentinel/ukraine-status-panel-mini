# Timer

The panel can count down the time: a usual timer, or rounds of work with
breaks between them.

## How to start it

On the settings page open **Screens** and find the card **Timer**:

1. Type the minutes (1 to 180).
2. For work with breaks also type the number of rounds (1 to 8) and the
   minutes of a break (1 to 60). With one round there are no breaks.
3. Press **Start**. Nothing has to be saved.

The button **4 × 25 minutes of work** starts four rounds of 25 minutes with
breaks of 5 minutes. **Stop** ends the timer at once.

A smart home can start it too: [LOCAL_API.md](LOCAL_API.md#start-a-timer).

## What the panel shows

- The time left in large digits and a bar that fills up. A break is green.
- With rounds the title says which one it is, for example "Work 2/4".
- "Time is up" for one minute at the end. Then the usual screens go on. The
  panel has no loudspeaker, so there is no sound.

The timer stays on the screen while it runs. What comes before it:

| What | What happens |
| --- | --- |
| An alert, with the priority alert screen on | The alert screen, as always. The timer goes on counting |
| An alert, with the priority alert screen off | The timer has the colour (or the frame) and the footer of the alert. The full-screen alert in the rotation keeps its turn |
| The test alert | The test alert screen |
| A message (`/api/notify`, MQTT) | The message for its seconds |
| A screen asked for with "show now" or by touch | That screen for one turn, then the timer again |

## Good to know

- The timer is kept only in memory. A restart of the panel or a firmware
  update ends it.
- It does not depend on the clock: it also counts before the time is set.
- With a screen that is off at night the timer cannot be seen.

## Leave it out of a build

`-D USP_MINI_TIMER=0` ([BUILD.md](BUILD.md)).

Tests: `tests/test_timer.cpp` (the count), the pictures `timer-*` in
`tests/screens`, `tests/timer.cjs` (the settings page).
