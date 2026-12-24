# Several panels

`tools/panels.py` looks after several panels from a computer in the same
home network. It answers three questions:

- which panels are there, and which of them do not answer;
- which firmware version does each one run;
- what is different in their settings.

The script only reads. It never changes a setting, never restarts a panel
and never installs firmware: do that on the web page of each panel. The
panels do not know about each other, need no new firmware for this and
send nothing outside the home network.

## Set it up

1. Install Python 3.8 or newer and the two packages the script needs:

   ```
   pip install loguru requests
   ```

2. In the project folder write the file `panels.json`:

   ```json
   {"panels": [
       {"name": "Kitchen", "host": "192.168.1.50"},
       {"name": "Office", "host": "usp-pro-a1b2c3.local"}
   ]}
   ```

   | Field | Meaning |
   |---|---|
   | `name` | any name you like, different for every panel |
   | `host` | the IP address of the panel or its network name, without `http://` |
   | `user` | login name of the web page; may be left out when it is `admin` |

   At most 32 panels. Git ignores this file, so your addresses do not get
   into the project. To keep it somewhere else, add `--file PATH`.

**Password.** Do not write passwords into the file: the script refuses
it. When a panel has a web password, the script asks for it. If all your
panels have the same one, put it into the environment variable
`USP_PANEL_PASSWORD` and it does not ask.

## The list and the versions

```
python3 tools/panels.py list
```

```
Name     Address               Firmware   Version  Commit        Network name      Running    Newer version
Kitchen  192.168.1.50          esp8266    0.6.1    1a2b3c4d5e6f  usp-ultra-d85812  3 d 4 h    no
Office   usp-pro-a1b2c3.local  pro-touch  0.6.0    0f9e8d7c6b5a  usp-pro-a1b2c3    2 h 10 min 0.6.1
Hall     192.168.1.52          no answer
```

- **Firmware** is the build: the board and what was left out of it. Every
  board has its own file, so never install the file of another panel.
- **Commit** is the exact source of the firmware. Two test versions can
  have the same number and different commits.
- **Newer version** is what the panel found itself at its last check:
  "no" when it found none, "not known" when the check has not worked yet.

The script warns when the versions differ and when two panels use one
network name (then the name opens only one of them: type another name on
the Wi-Fi tab, or leave it empty for the automatic one).

## What differs in the settings

```
python3 tools/panels.py compare
python3 tools/panels.py compare Kitchen Office
```

```
Compared: Kitchen, Office. Different settings: 2

== Different settings ==

Time of one screen, seconds (clock.miniRotateSec)
  Kitchen  15
  Office   30

== Settings of the device itself, often different on purpose ==

Brightness, % (brightness)
  Kitchen  50
  Office   70
```

Settings that are the same everywhere are not shown. In brackets is the
name of the setting in the settings copy (`GET /api/export`). A setting of
a newer firmware that the script does not know yet is shown under that
name alone. "This firmware does not have it" means that the panel runs an
older version or a build without that function; an own weather place found by
search also looks like this next to a place from the list.

The second part holds what belongs to one device: its network name,
brightness, picture and colours, and its MQTT topic.

The script reads the ordinary copy, which has no passwords and no keys, so
it cannot say whether two passwords are the same. It does hold the names of
your Wi-Fi networks and your weather place: think of that before you show
the result to somebody.

There is also a warning when two panels write to one MQTT topic: they
overwrite each other's values in the smart home. Leave the topic empty on
the MQTT tab and every panel uses its own.

## What was checked

- With made-up panels on a computer: `tests/test_panels.py` (list,
  versions, comparison, passwords, silent panels, wrong answers).
- **Not checked yet:** two or more real panels at once.

Moving settings from one panel to another is a different task with its
own checks on real panels:
[issue 314](https://github.com/iSentinel/ukraine-status-panel-mini/issues/314).
