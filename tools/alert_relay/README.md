# Own alert server: installation

A small program for a computer at home that is always on. It asks the alert
services and tells your panels about an alert at once. What the panel does
with it and what it does not promise: [docs/ALERT_RELAY.md](../../docs/ALERT_RELAY.md).

It is meant for your own panels in your own network. Do not open its port
to the internet.

You need Linux with Python 3.11 or newer, a clock set by the network (every
usual system has that) and a fixed address of this computer in the router.

## Installation

1. Copy the program and its library:

   ```
   cp -r tools/alert_relay ~/alert_relay
   cd ~/alert_relay
   python3 -m venv venv
   venv/bin/pip install -r requirements.txt
   ```

2. Make the file with the secrets, readable only by you:

   ```
   cp alert-relay.env.example alert-relay.env
   chmod 600 alert-relay.env
   venv/bin/python alert_relay.py key
   ```

   Write the printed key into `alert-relay.env` after `ALERT_RELAY_KEY=`.

3. Try it: start the server in one window and ask it in another, here for
   Kyiv (31).

   ```
   set -a; . ./alert-relay.env; set +a
   venv/bin/python alert_relay.py serve
   venv/bin/python alert_relay.py check --region 31
   ```

   The answer is `CLEAR`, `YELLOW`, `RED`, or `UNKNOWN` while not every
   service has answered. Both windows need the first line. Stop the server
   with Ctrl+C.

4. Let it start by itself:

   ```
   mkdir -p ~/.config/systemd/user
   cp alert-relay.service ~/.config/systemd/user/
   systemctl --user daemon-reload
   systemctl --user enable --now alert-relay
   loginctl enable-linger
   ```

   What it writes: `journalctl --user -u alert-relay -f`.

5. On the settings page of the panel, tab "Alerts", card "Own alert server":
   switch it on, enter the address of the computer, the port 8642 and the
   key. The Status tab then says "connected".

If the computer has a firewall, let TCP port 8642 in from the home network
only. All options: `alert_relay.py --help`, `alert_relay.py serve --help`.

## Services it asks

| Service | How often | Token |
| --- | --- | --- |
| siren.pp.ua, a copy of the official list | every 5 s | none |
| alerts-api.dan.org.ua, a copy of the official list | every 10 s | none |
| alerts.in.ua | every 12 s | your own, optional |

It works without any token. An alert of any service counts; an all-clear
needs a fresh answer of every service in use. While one is silent the
server still passes on alerts of the others, but no all-clear. A service
that says "forbidden" or "too many requests" is left alone for 5 minutes.

### Your own token

Request a token of alerts.in.ua at <https://alerts.in.ua/api-request>. It is
personal and secret. Write it only into `alert-relay.env` after
`ALERTS_IN_UA_TOKEN=` and restart: `systemctl --user restart alert-relay`.
The panel does not need it and never receives it.

alerts.in.ua asks for no more than 8 to 10 requests a minute from one
internet address, whatever program sends them. The server uses 5 of them.
If another program at home asks alerts.in.ua too, slow it down to at most
3 a minute.

The reading of alerts.in.ua is checked with made-up answers written after
its documentation. It has not run with a real token yet, so look at the log
after switching it on: it must say `alerts.in.ua: answers`.

## When something is wrong

| The Status tab says | What to do |
| --- | --- |
| enter the address and the key | Fill in the card in the tab "Alerts" |
| the server does not answer | Is the program running? Right address and port? Firewall? |
| the server closed the connection | Look at the log. "unknown place": the server does not know this district (see the limits in docs/ALERT_RELAY.md) |
| the keys differ | Enter the key of `alert-relay.env` in the panel again |
| the clocks differ | Check the time of the computer: `timedatectl` |
| no alert reported, but the server cannot confirm the all-clear | A service does not answer: look at the log. Or a community of your district has had an alert for over a day: then this is normal |
| closed for a moment: the panel needs the memory | Nothing: it connects again by itself |

In every one of these cases the panel shows alerts from its usual sources,
as without the server.
