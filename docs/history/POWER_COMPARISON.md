# Power comparison and SvitloBot screen

Development build 0.6.0-dev11. Existing choices for bands, list and grid
are unchanged. The new screen and both comparison views are opt-in.
The running RC10 observation uses the previous firmware.

## Setup

1. In Screens enable Power. In Power select the operator and group.
2. Choose one of the two comparison layouts below. Configure the
   corresponding data source. The voltage page is optional.
3. In Screens enable SvitloBot status to see the source and the result
   of the last report. This checkbox alone does not enable reporting.
   In the SvitloBot menu configure the desired mode separately.

| Layout | Source | Upper strip | Lower strip |
| --- | --- | --- | --- |
| Plan vs actual (3) | Selected Shelly phase | Current published schedule | Latest measurement in each five-minute bin |
| Plan and IP estimate (4) | Existing SvitloBot Host mode | Current published schedule | Estimated state from the monitored device |

For IP monitoring select a device that loses power with the mains.
A device running on backup power can still reply during an outage.
The IP layout reuses existing checks and the configured off delay.
It is available on schedule builds without Shelly. NoPower builds can
use the separate SvitloBot status page without a schedule.

## Reading the chart

Each pair shows twelve hours in Kyiv time. The upper strip uses the
existing schedule colours. Green means no scheduled interruption,
orange a planned outage, grey a possible outage and dark a gap.
The current comparison only uses a definite slot from a fresh schedule.
The schedule can be revised during the day. The chart shows the latest
published plan and does not archive earlier forecasts.

| Lower strip | Shelly | IP estimate |
| --- | --- | --- |
| Green | At least 50 V on the selected phase | Reply received |
| Orange | Below 50 V | Likely off after the failure threshold and configured delay |
| Yellow dash | Failed reading | Waiting after a missed reply |
| Dark | No sample | No usable estimate |

The 50 V threshold matches the project's existing mains classification.
The voltage page still provides the detailed voltage ranges. A lost
meter connection does not produce a zero reading. IP reachability is
indirect. Network failures can resemble an outage. The estimate needs a
previous successful check and at least three missed checks. A missing
Wi-Fi connection does not produce a new affirmative outage estimate.
The comparison does not alter SvitloBot's notification policy.

The cube stores one latest sample per five-minute bin in 80 bytes of
RAM. Empty intervals are not filled. Reboot, source changes, a new
Kyiv date and backwards time corrections clear the affected history.
As on the schedule page, DST transition days have no detailed timeline.
There is no measured outage duration or continuous coverage guarantee.

## SvitloBot status

The upper card shows Panel, Shelly, IP ping or disabled, with the
current local status. The lower card shows PING or PING OFF, minutes
since the request and the HTTP result. HTTP 200 indicates acceptance
by the endpoint. It cannot verify Telegram delivery. The screen covers
missing replies, failed ping startup, Wi-Fi loss, service connection
errors, key rejection, HTTP 429 and other HTTP errors. The channel key
and monitored address are never printed by this screen.

## Acceptance

Run the host tests and the offline Chromium checks in tests/rates_menu.cjs.
Then use a separate bench or wait for the RC10 observation to finish.
Check the LCD, no-data colours, mode changes, numeric voltage, error
recovery, power restoration and retention of the selected screens after
reboot. Test host failure and service error responses with fixtures.
Keep the existing channel out of synthetic outage tests.
