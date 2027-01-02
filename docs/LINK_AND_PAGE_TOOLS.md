# Tools for connection trouble and for the settings page

Which tool to take, how to run it and what its answer means. All of them run
on a computer and change nothing on a panel.

| Question | Tool |
|---|---|
| The panel is sometimes not reachable. When and why? | `tools/usp_link_check.py`, then `tools/usp_link_report.py` |
| Does the page of my panel open every time, and how fast? | `tools/check_page.cjs --url` |
| Is every tab in order, in every language and on a phone? | `tools/check_page.cjs` |
| How does the page behave on a bad connection? | `tools/mock_panel.py --link` |
| Does a panel stay healthy under load? | `tools/panel_stress.py` |
| Did the panel lose the Wi-Fi after a restart? | `tools/wifi_log_check.py` |
| How does an SDC2 behave under load and after a Wi-Fi loss? | `tools/sdc2_board_check.py`, see [SDC2_BOARD_CHECK.md](SDC2_BOARD_CHECK.md) |

Every tool explains its options with `--help`.

## Watch the connection of a panel

You need Python 3.9 or newer on a computer in the same home network, and the
address of the panel (see the list of devices of the router).

```
python tools/usp_link_check.py 192.168.1.57 --minutes 60 --page-every 10
```

Every 30 seconds this asks for the status once, or for the whole page every
tenth time, and sends two pings, a short and a long one. Give two addresses to
watch two panels at the same time: that tells trouble of one panel from
trouble of the router. The measurements go to a new file
`usp-link-<date>.jsonl`. It has no network name, address or password in it.

Then let the file be explained:

```
python tools/usp_link_report.py usp-link-20261231-101500.jsonl
```

For each panel the report says how many requests failed, how long the answers
took, how many pings were lost, whether the panel restarted, and lists every
bad interval with a likely reason:

| Reason in the report | What it looks like |
|---|---|
| nothing answers, not even pings | the panel is off, restarts, or is not in the network |
| the panel answers pings, but takes no connection | its web server is stuck or full |
| short pings pass, long ones are lost | the radio loses long packets |
| the connection is there, but the answer starts late or never | the panel is busy, most often with a download |
| the connection was cut, or the answer came in slowly | lost packets or too little memory |
| the panel answered with an error code | the connection is fine, the request was refused |
| the request failed, and the pings do not say why | ping does not work on this computer |

When the uptime does not fit the clock, for example 30 s and a minute later
40 s, the panel restarted in between or the clock of this computer was changed.
The report lists such a moment as "not clear" with the numbers before and
after, and adds nothing to the counts.

The report also says what to check next. A reason is a hint, not a proof:
short trouble between two measurements is not seen. With `--json` the same
facts are written for another program. The exit code is 1 when there was a
bad interval, 2 when there was nothing to read.

## Try the page on a bad connection

```
python3 tools/mock_panel.py --link silent
```

This is the made-up panel with a fault. Only the answers of `/api/` are
spoiled; the page itself always opens.

| Fault | The answer |
|---|---|
| `slow` | comes after 3 seconds |
| `late` | comes after 12 seconds, when the page has given up |
| `silent` | never comes |
| `cut` | stops in the middle |
| `close` | the connection is closed without an answer |
| `error` | is a refusal, 503 |

`cut 3` spoils one answer in three. Change the fault while the page is open:

```
curl -d "cut 3" http://localhost:8080/mock/link
curl -d good http://localhost:8080/mock/link
```

`tests/bad_link.cjs` checks the page with these faults: it must say that the
panel is unavailable, keep what was typed, not send requests on top of each
other, and be well again by itself.

## Look through the whole page

Once, in the project folder: `npm ci` and
`npx playwright-core install --with-deps --only-shell chromium`
(see [BUILD.md](BUILD.md)). Then:

```
node tools/check_page.cjs
node tools/check_page.cjs --shots /tmp/page
node tools/check_page.cjs --url http://192.168.1.57/ --opens 20
```

The tool opens every tab in three languages, three widths (phone, tablet,
computer) and both themes. It reports script errors, failed requests, tabs
wider than the window, texts that do not fit their button, fields without a
name for screen readers and ids used twice. `--shots` saves a picture of each
tab. `--opens` opens the page several times and shows how long it took.

On a real panel (`--url`) only the page, the settings, the status, the numbers
of its pictures, the event history and the doses of medicines are read. Every
other request is stopped in the browser, so
nothing can be changed, and the radio is not taken away by a search for
networks. Pictures of a real panel show its network name, address, place and
medicines: do not publish them. For a panel with a password set the environment
variables `USP_PANEL_USER` and `USP_PANEL_PASSWORD`.

A picture and a quick answer here are not a test on a panel: speed and memory
of a real panel are seen only with `--url`.
