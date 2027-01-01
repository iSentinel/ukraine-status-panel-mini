# What each feature costs

How many bytes a firmware gets smaller when one feature is left out.
Use it to choose what to leave out of [your own build](CUSTOM_BUILD.md),
or to see where the room goes when a ready-made build gets full.

**Do not add the numbers up.** Features share code: two features left out
together do not save the sum of their two rows. A feature
also takes away the ones that cannot work without it ("Goes with it").

Measured on 1 January 2027 with every feature as the starting point:

| | SmallTV Ultra | SDC2 |
|---|---:|---:|
| Firmware file | 973,712 | 1,440,608 |
| Free in the program slot | 70,752 | 132,256 |
| Static memory | 40,840 | 39,168 |
| Settings page (part of the file) | 102,451 | 102,451 |

Saved by leaving out one feature, in bytes, the largest first:

| Left out | Goes with it | Ultra: file | SDC2: file | Ultra: memory | SDC2: memory | Settings page |
|---|---|---:|---:|---:|---:|---:|
| Outage schedule and SvitloBot (`power`) | voltage, powerTotals, homeDiag | 36,352 | 38,464 | 828 | 408 | 7,007 |
| Alert map of Ukraine (`map`) |  | 22,400 | 22,560 | 160 | 152 | 2,396 |
| MQTT and Home Assistant report (`mqtt`) | mqttWidgets | 19,696 | 20,816 | 840 | 544 | 2,444 |
| Home server screen (`widgets`) | mqttWidgets | 17,712 | 18,880 | 224 | 112 | 770 |
| PC sensors screen (AIDA64) (`aida64`) |  | 15,712 | 16,352 | 320 | 120 | 5,077 |
| Sports screen (`sports`) | events | 15,648 | 15,968 | 228 | 136 | 1,596 |
| Screens the owner builds (`ownScreens`) |  | 8,816 | 9,168 | 52 | 32 | 4,030 |
| Home server screen fed over MQTT (`mqttWidgets`) |  | 8,624 | 9,184 | 140 | 96 | 721 |
| Currency rates (`currency`) |  | 7,136 | 9,952 | 148 | 96 | 807 |
| Fuel prices and generator cost (`fuel`) | fuelAverage | 6,960 | 7,120 | 392 | 128 | 2,405 |
| Shelly voltage screen (`voltage`) |  | 6,912 | 7,088 | 236 | 112 | 564 |
| Event history (`history`) |  | 6,304 | 6,448 | 136 | 64 | 3,011 |
| Own alert server at home (`alertRelay`) |  | 5,840 | 6,224 | 8 | 8 | 1,457 |
| Crypto prices (`crypto`) |  | 5,600 | 5,552 | 184 | 72 | 991 |
| Events and reminders (`events`) |  | 4,784 | 5,088 | 52 | 56 | 0 |
| Nearest targets (`nearest`) |  | 3,712 | 4,080 | 32 | 16 | 0 |
| Own time of a screen, pinned screen, screens on an event (`smartRotation`) |  | 3,360 | 3,568 | 16 | 16 | 1,358 |
| Timer (`timer`) |  | 2,736 | 3,024 | 44 | 16 | 826 |
| World clocks (`world`) |  | 2,256 | 2,096 | 512 | 496 | 408 |
| New Year look of the clock screen (`newYear`) |  | 2,048 | 2,016 | 0 | 0 | 0 |
| Energy saving (`saving`) |  | 1,808 | 1,936 | 8 | 8 | 996 |
| Today's totals on the Power screen (`powerTotals`) |  | 1,584 | 1,440 | 0 | 0 | 142 |
| Average fuel price row (`fuelAverage`) |  | 1,552 | 1,408 | 84 | 32 | 128 |
| Shelly and SvitloBot diagnostics (`homeDiag`) |  | 1,344 | 1,408 | 0 | 0 | 189 |
| Panel diagnostics screen (`diag`) |  | 1,248 | 1,424 | 4 more | 0 | 0 |
| Weather on the clock screen (`clockWeather`) |  | 928 | 1,040 | 4 more | 0 | 0 |
| Colour themes of the screens (`themes`) |  | 560 | 656 | 0 | 0 | 331 |

"File" is the whole `firmware.bin`, the settings page included. "Memory" is
static memory only: what a feature takes while it works is not counted.
"4 more": the build without the feature takes 4 bytes more, because the rest
is laid out differently.

## How it was measured

Every row is a real build; the firmware was not run on a panel for this.
GitHub Actions, workflow **Build without each feature**:

- Ultra: [run 53122524182](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/53122524182),
  commit 245067b3; framework-arduinoespressif8266 3.30102.0,
  toolchain-xtensa 2.100300.220621.
- SDC2: [run 53124457896](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/53124457896),
  commit 40bab841 (the same firmware sources); platform-espressif32
  55.03.313, framework-arduinoespressif32 3.3.13, toolchain-riscv32-esp
  14.4.0+20261030.

The numbers change with every version. The workflow measures the Ultra again
once a week, and any board on a click. On your own computer:

```
python3 tools/feature_sizes.py --board ultra --output sizes.md
```
