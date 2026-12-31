# Check an SDC2 board: memory under load and the return to the Wi-Fi

These are the two measurements of
[issue 553](https://github.com/iSentinel/ukraine-status-panel-mini/issues/553).
They need a real SDC2 panel and a computer in the same home network. The
script `tools/sdc2_board_check.py` only reads the status of the panel and
sends pings. It changes no setting, and its results have no network names,
addresses or passwords in them.

You need Python 3.9 or newer and two packages:

```
pip install loguru requests
```

Write down the firmware version, the date and what the results say. Results
of a computer test are not results of a board.

## 1. Memory and alert checks under load

Three runs of the same length show what reading the panel costs. For a fair
comparison every run starts the same way:

1. Close every page of the panel, on phones too, and stop other programs
   that read it (Home Assistant, `usp_link_check.py`).
2. Take the power off and on. Wait until the clock and the alert state are
   on the screen. The script refuses a panel that has been running for more
   than five minutes.
3. Start the run:

   ```
   python3 tools/sdc2_board_check.py load --host 192.168.1.57 --mode idle --minutes 30 --output idle.json
   python3 tools/sdc2_board_check.py load --host 192.168.1.57 --mode page --minutes 30 --output page.json
   python3 tools/sdc2_board_check.py load --host 192.168.1.57 --mode second --minutes 30 --output second.json
   ```

| Mode | What reads the panel during the run |
|---|---|
| `idle` | nothing, there are only pings |
| `page` | the settings page that you open right after the start |
| `second` | the script, once a second, one request at a time |

In the `page` run **keep the tab of the settings page visible all the time**.
A page in the background stops asking the panel, and the run would silently
become a second `idle` run.

The script reads the status once before and once after every run. Compare the
three files:

```
python3 tools/sdc2_board_check.py compare idle.json page.json second.json
```

How to read the table:

- **not measured** means that the panel did not send this number. It is not
  zero. The number of answered web requests comes only from a build with
  diagnostics; one request in it is the script's own first read.
- **Free memory at the end** and **Largest block at the end** are samples of
  one moment. The rows **Lowest ... since the start** are what counts for
  memory: the panel keeps them itself.
- **none reported** for the Wi-Fi losses: the panel sends them only after the
  first loss, and firmware before 0.6.2 never does.
- **Restarted during the run: YES** makes the run useless for a comparison.
  Write down the reason of the restart from the page of the panel and repeat
  the run.
- **Seconds skipped by slow answers**: the script never makes up for a slow
  answer with several requests at once.

## 2. The return to the Wi-Fi with two saved networks

The question: does the panel join the network that it asks for?

1. Save exactly two networks in the panel. The first one is your home
   network, the second one a network that is **not** switched on, for example
   the hotspot of a phone.
2. Start the watch:

   ```
   python3 tools/sdc2_board_check.py return --host 192.168.1.57 --minutes 15 --output return.jsonl
   ```

3. Switch the 2.4 GHz Wi-Fi of the router off for 10 seconds and on again.
   Wait until the script prints a line. Repeat it with 60 seconds. The
   computer must stay in the network by cable or on 5 GHz.
4. To see a change of the network, switch the second network on while the
   first one is off. The panel can then have another address, and the script
   does not follow it: restart the watch with the new address.

Each loss gives one line:

| Field | Meaning |
|---|---|
| `at` | when the loss began, in seconds since the start of the panel |
| `ms` | how long the panel had no address |
| `reason`, `lastReason` | the first and the last reason code |
| `joins`, `moves` | joins that the panel started, and how many of them went to another saved network |
| `goodAlertAtMostSec` | from the beginning of the loss to the latest good alert check seen after it. The first good check may have been earlier, so the real time is this or less |
| `askedOther` | the panel asked for the other network last |
| `joinedOther` | it joined the other network |
| `wrongNetwork` | **true is the fault**: it asked for one network and joined the other |

`null` means not known, for example because two losses came between two reads,
or because the next loss came before a good alert check was seen.
`{"missedLosses": 2}` means that two more losses are only counted: the panel
keeps the details of the last four.
`{"restarted": true}` means that the panel restarted.

If `wrongNetwork` is true, add the line and the firmware version to issue 553.
Without that fault nothing has to be changed in the firmware.
