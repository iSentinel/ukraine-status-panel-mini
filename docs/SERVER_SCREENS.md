# PC sensors, Proxmox and GitHub on the panel

Two scripts bring more sources to two screens the panel already has. The
firmware does not change, and the panel never gets a key or a password of
these services.

| Source | Script | Screen | Runs on |
|---|---|---|---|
| LibreHardwareMonitor | `tools/pc_sensors.py lhm` | PC sensors (AIDA64) | the Windows PC |
| HWiNFO | `tools/pc_sensors.py hwinfo` | PC sensors (AIDA64) | the Windows PC |
| Proxmox VE | `tools/server_to_panel.py proxmox` | Home server | any computer that is always on |
| GitHub | `tools/server_to_panel.py github` | Home server | any computer that is always on |

Both need Python 3.8 or newer and `pip install loguru`. `--help` explains
every option, and `--show` prints the values without a panel. Which files
have the two screens: [FIRMWARE_MATRIX.md](FIRMWARE_MATRIX.md), columns
"AIDA64" and "Widgets".

Alerts come first on both screens, as before.

## PC sensors without AIDA64

The panel reads the PC sensors from AIDA64 over the home network.
`pc_sensors.py` answers in the same way with the readings of another
program, so everything in [AIDA64.md](AIDA64.md) about the screen, its
colours, its priority and its place in the rotation holds here too.

1. Prepare one program:
   - **LibreHardwareMonitor** 0.9.5 or newer (free, no time limit): Options,
     Remote Web Server, Run. Keep port 8085 and leave the password of the
     web server off. To keep other computers away from it, choose the
     address 127.0.0.1 there.
   - **HWiNFO64**: Settings, tick "Shared Memory Support". The free version
     switches it off again after 12 hours; the panel then takes the screen
     out of the rotation until it is switched on again.
2. Check the readings: `python tools/pc_sensors.py lhm --show` (or
   `hwinfo`). A sensor the PC does not have is a dash.
3. Start it without `--show` and let Python through the Windows firewall
   for private networks only. If AIDA64 uses port 8080 on this PC, add
   `--port 8081`.
4. On the AIDA64 tab of the panel switch on "Read PC sensors" and enter the
   IPv4 address of the PC and this port.
5. To start it with Windows: Task Scheduler, Create Task, trigger "At log
   on", action `pythonw.exe` with the argument
   `C:\usp\pc_sensors.py lhm`.

| Reading | LibreHardwareMonitor | HWiNFO |
|---|---|---|
| CPU load | CPU Total | Total CPU Usage |
| CPU temperature | CPU Package, Core (Tctl/Tdie), Core (Tdie), Core (Tctl) | CPU (Tctl/Tdie), CPU Package |
| CPU power | CPU Package, Package | CPU Package Power, CPU Package Power (SMU) |
| Memory in use | Memory (not the virtual one) | Physical Memory Load |
| Drive temperature | Temperature, Composite Temperature | Drive Temperature |
| Download, upload | Download Speed, Upload Speed | Current DL rate, Current UP rate |
| Frame rate | Fullscreen FPS (AMD graphics only) | Framerate (needs RivaTuner Statistics Server) |
| GPU load | GPU Core, D3D 3D | GPU Core Load, GPU Utilization, GPU D3D Usage |
| GPU temperature | GPU Core | GPU Temperature |

The first name in a cell that the PC has is used; of several sensors with
that name, the largest value. The names are English in both programs, also
when HWiNFO shows them in another language.

The readings go over plain HTTP, as those of AIDA64: use it only in a home
network. At most 8 connections are open at the same time (a panel uses
one); a further one is closed at once.

## Proxmox

The screen shows the processor and memory load of all servers together,
the fullest storage, and how many virtual machines and containers run. In
a cluster with a server that is off, the first line becomes "Servers 1/2"
in red.

1. Switch the screen on: Screens, Screen rotation, Home server.
2. Make a key that may only read. On the Proxmox server:

   ```sh
   pveum user add panel@pve
   pveum acl modify / --users panel@pve --roles PVEAuditor
   pveum user token add panel@pve panel --privsep 0
   ```

   The last command prints the secret once.
3. Copy `/etc/pve/pve-root-ca.pem` from the server. It is not a secret: the
   script uses it to make sure that it talks to your server. A server with
   a public certificate does not need it.
4. Copy `server_to_panel.py` and `ups_to_panel.py` from `tools/` into one
   folder, for example `/opt/usp`.
5. Keep the key in a file that only you can read, for example
   `/opt/usp/keys` (then `chmod 600 /opt/usp/keys`):

   ```sh
   export PROXMOX_TOKEN='panel@pve!panel=SECRET'
   ```
6. Run it every minute (`crontab -e`):

   ```text
   * * * * * . /opt/usp/keys; python3 /opt/usp/server_to_panel.py proxmox --url https://192.168.1.5:8006 --ca /opt/usp/pve-root-ca.pem --panel http://192.168.1.50
   ```

The processor turns yellow above 80 % and red above 95 %, memory above 85
and 95 %, a storage above 80 and 90 %. The certificate is always checked;
there is no option to switch that off.

## GitHub

The screen shows the state of the checks (GitHub Actions) on the main
branch, how many of its last 20 runs passed, and the numbers of open pull
requests and issues. "Failed" means that the newest run of at least one
workflow failed. "Unclear" means that none failed, but the newest run of
one was cancelled or waits for a person. Runs of pull requests do not
count, and cancelled runs are left out of the number of passed runs.

```text
*/5 * * * * python3 /opt/usp/server_to_panel.py github --repo owner/name --panel http://192.168.1.50
```

A public repository needs no key, but GitHub then answers only 60 requests
an hour, and each call makes three: ask every 5 minutes, not more often.
For a private repository make a fine-grained personal access token for
this one repository with read access to Actions, Metadata and Pull
requests, and put it into the file with the keys as `GITHUB_TOKEN`.

## Several sources on the Home server screen

The screen keeps one text: the last one sent replaces the one before. To
see two sources in turn, send them at different minutes, for example
Proxmox at `*/2` and a UPS at `1-59/2`.

## When something is wrong

- The panel has a web password: put it into `PANEL_PASSWORD`.
- `409`: the Home server screen is switched off on the panel.
- `503`: the panel needs its memory for the alert checks just now. The next
  call sends the values again.
- The source does not answer: nothing is sent. Proxmox values turn grey
  after 3 minutes and leave after 13, GitHub values after 15 and 45.

## What was checked

- Host tests with made-up programs and servers: `tests/test_pc_sensors.py`
  (its messages are read by the panel's own code) and
  `tests/test_server_to_panel.py` (with a certificate made as Proxmox makes
  it).
- The names and the form of the data were taken from the source code of
  LibreHardwareMonitor and Proxmox VE and from the published description of
  the shared memory of HWiNFO.
- A real Proxmox VE 9.3.1 (26.12.2026): with a read-only key made as above
  the values agreed with those of the server, and the key could not change
  anything.
- Not checked yet: a real PC with LibreHardwareMonitor or HWiNFO, and the
  values on a panel.
