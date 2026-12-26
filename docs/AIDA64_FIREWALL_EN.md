# The panel does not see AIDA64: Windows firewall setup

[Українська](AIDA64_FIREWALL_UA.md) · [Русский](AIDA64_FIREWALL_RU.md) · [AIDA64 setup](AIDA64.md)

Use this guide when the AIDA64 tab of the panel's page says "The PC does
not answer". The panel connects to the PC by itself, and the Windows
firewall has to let it in.

If it says "AIDA64 changed its layout", the firewall already lets the panel
in: go to [The panel mentions the layout](#the-panel-mentions-the-layout).

A common cause: on the first start Windows asked whether AIDA64 may use
the network, and someone pressed Cancel. Windows then creates blocking
rules and does not ask again. A blocking rule is stronger than an allowing
one, so first lift the block for the home network, then add the permission.

## 1. Check that the firewall is the cause

AIDA64 must be running with RemoteSensor switched on
([steps 2 and 3 of the setup](AIDA64.md#setup)).

1. **On the PC itself** open `http://localhost:8080` in a browser. If it
   does not open, the firewall is not the cause. Check that RemoteSensor is
   on, the port is 8080 and the changes in AIDA64 are saved.
2. Find the address of the PC: Settings → Network & internet → Wi-Fi or
   Ethernet → your network, the line "IPv4 address", for example
   `192.168.1.10`.
3. **On a phone** in the same Wi-Fi network (mobile data off) open
   `http://192.168.1.10:8080` with your own address.

| Phone | What it means |
|---|---|
| The page opens | The firewall lets devices in. Check the address and the port on the AIDA64 tab of the panel, and that the panel is not in a guest Wi-Fi network. |
| The page does not open | The firewall may be the cause: go on to step 2. It can also be something else, for example a guest network (see "If it did not help"). |

## 2. Make the home network private

Settings → Network & internet → Wi-Fi or Ethernet → your network →
"Network profile type" → **Private network**. Do this only for your home
network, not in a cafe or a hotel.

## 3. Correct the rules

Choose one way: commands or the mouse.

### Way A: commands (faster)

1. Start AIDA64. Press Start, type `PowerShell`, right-click it and choose
   **Run as administrator**. Run all commands in this one window.
2. See where the program is and which blocks Windows itself made for it
   after its question. This command changes nothing:

   ```powershell
   $exe = (Get-Process aida64 | Select-Object -First 1).Path
   $blocks = Get-NetFirewallApplicationFilter | Where-Object Program -eq $exe | Get-NetFirewallRule | Where-Object { $_.Direction -eq 'Inbound' -and $_.Action -eq 'Block' -and $_.Enabled -eq 'True' -and $_.Name -like '* Query User{*' -and $_.Profile -match 'Any|Private' }
   $exe
   $blocks | Format-List Name, Profile
   ```

   The first line must be the path of `aida64.exe`. If it is missing, AIDA64
   is not running: start it and repeat the command. Below there are usually
   two entries, for TCP and for UDP. If there are none, go to item 4.
3. Lift these blocks for private networks only. In public networks (cafe,
   hotel) and in the network of an organisation the block stays. The former
   state is saved to the file `usp-aida64-rules.txt` in your user folder:

   ```powershell
   foreach ($rule in $blocks) {
       Add-Content "$env:USERPROFILE\usp-aida64-rules.txt" "$($rule.Name)|$($rule.Profile)"
       $keep = 'Domain', 'Public' | Where-Object { $rule.Profile -match "Any|$_" }
       if ($keep) { Set-NetFirewallRule -Name $rule.Name -Profile ($keep -join ', ') }
       else { Disable-NetFirewallRule -Name $rule.Name }
   }
   ```

4. Allow the program AIDA64 to accept connections on port 8080 only from
   devices of your home network:

   ```powershell
   Remove-NetFirewallRule -Name 'USP-Mini-AIDA64' -ErrorAction SilentlyContinue
   New-NetFirewallRule -Name 'USP-Mini-AIDA64' -DisplayName 'USP Mini AIDA64' -Direction Inbound -Program $exe -Protocol TCP -LocalPort 8080 -Profile Private -RemoteAddress LocalSubnet -Action Allow
   ```

If AIDA64 uses another port, put it in place of `8080`. The commands of item
4 can be repeated: the old rule `USP Mini AIDA64` is replaced by a new one.

The commands leave alone the blocks made by you, another program or an
administrator. If the phone still does not open the page after step 4, such a
block may be the reason: ask the person who set up the PC.

### Way B: with the mouse

1. Press `Win + R`, type `wf.msc` and press Enter.
2. On the left choose **Inbound Rules**.
3. Find the lines with AIDA64 that have a red "no entry" icon. Usually there
   are two, for TCP and for UDP. Double-click each of them:
   - if the top says that the rule was set by an administrator, or you are
     not sure where it comes from, change nothing and ask the person who set
     up the PC;
   - the tab **Programs and Services** must show the path of your
     `aida64.exe`;
   - on the tab **Advanced** write down which profiles are ticked and untick
     **Private**. If it is the only one ticked, close the window instead and
     choose **Disable Rule** with a right-click.
4. On the right press **New Rule** and go through the windows:
   - rule type: **Custom**;
   - program path: press Browse and choose `aida64.exe`, usually
     `C:\Program Files (x86)\FinalWire\AIDA64 Extreme\aida64.exe`;
   - protocol **TCP**, local port: Specific Ports, `8080`;
   - remote IP addresses: **These IP addresses** → **Add** → **Predefined
     set of computers** → **Local subnet**;
   - **Allow the connection**;
   - profile: leave only **Private**;
   - name: `USP Mini AIDA64`.

## 4. Check the result

Open the address on the phone again. If the page opens, look at the AIDA64
tab of the panel: "Read PC sensors" must be on, with the same address. The
panel tries again by itself, the readings appear within a minute.

## The panel mentions the layout

The message "AIDA64 changed its layout" means that the PC answered, but
instead of readings AIDA64 asks to load the layout again. Once after a
change in AIDA64 this is normal. If the message stays, check the layout. A
possible cause: it has no items, because the ready profile was not imported
or the changes were not saved.

1. In AIDA64 open File → Preferences → Hardware Monitoring → LCD → LCD
   Items. The list must have the lines `CPU_LOAD`, `RAM_LOAD` and others.
2. If the list is empty, download `usp-mini.rslcd` on the AIDA64 tab of the
   panel, press Import, choose this file and save with OK.
3. Close AIDA64 completely and start it again.
4. On the PC open `http://localhost:8080`. The page must show names and
   numbers, for example `CPU_LOAD 12%`. The panel shows them within a
   minute.

If this did not help, install the version of AIDA64 the panel was checked
with: **AIDA64 Extreme 8.50, build 8621**. On one PC the panel began to
receive readings after this version was installed. Then import the profile
again and save.

If the page has numbers and the panel still says the same, open
`http://localhost:8080/sse` and send us the text of that page.

## If it did not help

- **Another antivirus is installed** (ESET, Norton and others). It can have
  its own firewall, which the Windows rules do not change. Allow incoming
  TCP connections to port 8080 from the home network there.
- **The phone or the panel is in a guest network.** A guest network usually
  does not let devices reach the PC. Connect them to the main one.
- **It worked before and then stopped.** The router may have given the PC
  another address. Reserve the address for the PC in the router.
- **A work computer.** The rules may be set by the administrator of the
  organisation, so ask them.

Do not switch the firewall off and do not open port 8080 on the router:
the panel does not need it, and RemoteSensor sends its data without a
password.

## How to undo it

If you used the commands, run this in PowerShell as administrator. It
deletes the new rule and puts the blocks back as they were. If there is no
file `usp-aida64-rules.txt`, the blocks were not changed and only the first
line is needed:

```powershell
Remove-NetFirewallRule -Name 'USP-Mini-AIDA64'
Get-Content "$env:USERPROFILE\usp-aida64-rules.txt" | ForEach-Object {
    $name, $networks = $_ -split '\|'
    Set-NetFirewallRule -Name $name -Profile $networks -Enabled True
}
```

If there were no errors in red, you can delete the file
`usp-aida64-rules.txt`. If there were, keep it: it holds the former state.

If you used the mouse, delete the rule `USP Mini AIDA64` in the `wf.msc`
window, tick the profile **Private** again in the rules you changed, and
switch the disabled ones on: right-click → **Enable Rule**.
