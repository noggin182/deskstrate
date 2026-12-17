# Host daemons

A small program on each host that follows the core's `STATE` broadcasts
(`components/kvm_proto`, UDP 18200; the Mac hears them through its bridge)
and does what only the host can do:

| Situation (from `STATE`) | What the host does |
| --- | --- |
| Both monitors on my input | Extend |
| One monitor on my input | Mirror onto it (Windows: Duplicate) |
| No monitor on my input | Leave the layout alone |
| A monitor comes (back) to my input, awake | Wake my displays |
| The keyboard (HID hub) moves to me | Wake my displays |
| The desk is asleep (standby in `STATE`) | DDC standby (VCP D6 = 4) on the monitors showing my input |
| The desk is awake | DDC on (D6 = 1) on the monitors showing my input |

A monitor in standby on my input keeps its place in the layout. The desk's sleep is
held by the core (the keyboard's Sleep key or the deck's menu asks for it, and any other
request or key press wakes it), but only the host can do the DDC for its own input: the
core's DDC comes in over HDMI, which a Dell ignores for standby unless HDMI is showing.
The power rule is followed on every `STATE` (at most every third, about 6 s, while
nothing changes), not only when it changes. DDC only: the signal stays on, so there's no
"No signal" and the OS doesn't see a display sleep (which would lock the Mac). It assumes
the hosts never turn their displays off themselves: a monitor without a signal would be
switched back on to show "No signal".

The rules live in one place, `common/host_policy.h` (C++, used by both
daemons), with tests in `common/test_host_policy.cpp`:

```
c++ -std=c++17 -I components/kvm_proto/include -I host/common host/common/test_host_policy.cpp && ./a.out
```

The daemons send only `REQUEST`s without slots: an empty one
(`KR ---- --- ---`), sent until a `STATE` comes back so they find the core
without waiting for its heartbeat, and their own volume (`KR ---- 42% ---` from the
PC, `KR ---- --- 42%` from the Mac, see `common/level_report.h`) on every change,
every 10 s, and whenever a `STATE` shows it wrong. The core passes it on in `STATE`
for the deck's VOLUME card, and forgets a host's volume 30 s after its last report.

## Windows (PC)

One exe, `deskstrate-host.exe`, normally installed as a service:

- **Service** (`--service`, LocalSystem, starts at boot): owns UDP 18200 and the
  protocol, and gets suspend, shutdown and display on/off from the service
  manager, so the core hears about them even before anyone signs in.
- **Agent** (`--agent`): session 0 can't touch the displays, so the service
  starts its own exe as SYSTEM in the console session and passes it each display
  action (sleep, wake, extend, duplicate) over a pipe. The agent acts on
  whichever desktop is showing: the sign-in screen, the lock screen or the
  user's desktop. It's started on first use and again after it exits or another
  user takes the console.
- **Standalone** (no option): everything in one process with a tray icon, in
  the user's session only. For debugging, or a no-admin install; it can't act
  at the sign-in or lock screen.

Build (Visual Studio 2022 with the C++ workload, or take the
`deskstrate-host-windows` artifact from the "Host daemons" workflow run):

```
cmake -S host/windows -B host/windows/build -A x64
cmake --build host/windows/build --config Release
```

Install the service from an elevated PowerShell. It copies the exe to
`%ProgramFiles%\Deskstrate`, registers the service (restart on failure) and adds
a firewall rule for UDP 18200 from the local subnet:

```
powershell -ExecutionPolicy Bypass -File host\windows\install.ps1 -Exe host\windows\build\Release\deskstrate-host.exe
```

`-User` installs the standalone tray app instead (Startup shortcut, no admin;
allow the firewall prompt on Private networks). `-Uninstall` removes either.

The keyboard's Fn+knob (while the keyboard is on the Mac) presses the PC's volume
keys, with Windows' usual on-screen indicator. DDC goes through dxva2, in the agent.

### Keyboard backups

While the keyboard (the Deskstrate Q3 Max, VID 3434 PID 0831) is on the PC, the daemon
reads its VIA settings (keymap, knob and macros) over raw HID, as usevia.app does: a few
seconds after it arrives (a KVM switch or a plug-in) and every 15 minutes while it stays.
Reading writes nothing to the keyboard. When anything changed since the last backup it
saves a new one, and keeps the last 20:

- service: `%ProgramData%\Deskstrate\via-backups`, readable only by SYSTEM and
  Administrators (macros can hold passwords);
- standalone: `%LOCALAPPDATA%\Deskstrate\via-backups`.

If the keyboard comes back with its macros empty while the last backup had some (its
EEPROM was reset: Esc at power-up on old firmware, Fn+J+Z, or power lost while QMK
rewrites its flash), a Yes/No box on the desktop offers to restore that backup. Yes
writes it back and checks it by reading it again; No keeps the keyboard as it is and backs
that up instead. Nothing is restored without asking. The log only gets counts (keys and
knob slots that differ), never macro text. `--no-keyboard-backup` turns it off. The files
use the format in `common/via_backup.h` (tests: `common/test_via_backup.cpp`).

Logs: `%ProgramData%\Deskstrate\service.log` and `agent.log` (service), or
`%LOCALAPPDATA%\Deskstrate\host.log` (standalone). Options `--no-topology` and
`--core <ipv4>` (send to the core instead of broadcasting) go after `--service` in the service's command line.

## macOS (Mac)

A LaunchAgent (`com.deskstrate.host`) in the user's session, restarted if it
exits. Needs the Xcode command line tools (`xcode-select --install`).

```
make -C host/mac cert        # once: a signing certificate, so rebuilds keep Accessibility
make -C host/mac install     # build, install to ~/Library/Application Support/Deskstrate, start
./mac-install.sh             # from the repo root: git pull, then make install
make -C host/mac uninstall
host/mac/build/deskstrate-host --list-displays   # serials, origins, mirroring
```

Log: `~/Library/Logs/Deskstrate/host.log`. The Dells are found by EDID serial
(810562882 left, 810959170 right); if `--list-displays` shows other serials,
pass `--left-serial` / `--right-serial` (add them to `ProgramArguments` in
`com.deskstrate.host.plist`).

### The bridge (docked / undocked)

The Mac is on a work VPN that lets LAN broadcasts in but nothing out, so the daemon
never touches the network. It talks to the core through the bridge on the dock
(`firmware/bridge`), which passes messages to and from UDP 18200. The bridge being
plugged in is how the daemon knows it's docked. It understands two kinds of bridge:

- **HID bridge** (current bridge firmware): the "Deskstrate" USB device (`1209:0001`,
  `docs/usb-ids.md`). The daemon opens its vendor HID interface and swaps STATE, REQUEST
  and LOG reports with it (`docs/usb-hid.md`). Any such device is used: no serial number
  to pin, no driver, no permission prompt. The bridge turns the keyboard's volume steps
  into media keys itself, so the daemon doesn't see them.
- **Serial bridge** (older bridge firmware): `kvm_proto` one message per line on the
  board's USB Serial/JTAG port.

- **Docked:** it asks for a `STATE`, follows the rules above, reports the Mac's volume
  and mute (CoreAudio listeners on the default output), and copies the bridge's own logs
  into host.log as `bridge: ...`.
- **Undocked** (or the bridge unplugged): it does nothing at all: no socket, no timers,
  no audio listeners. Nothing is sent on the office network.

It only opens the serial bridge whose USB serial number (the board's MAC) it was
installed with; any other ESP plugged in is logged and ignored. `make install` finds that
number in this order: `BRIDGE_SERIAL=...` on the command line, the one the installed
LaunchAgent already has, or the only Espressif port plugged in; with none, only the HID
bridge is used. To see what's plugged in: `host/mac/build/deskstrate-host --list-bridges`.
No Local Network permission is needed any more.

To flash a HID bridge over its cable (no BOOT button, no esptool):
`host/mac/build/deskstrate-host --update firmware.bin`, with the bridge's
`firmware/bridge/build/deskstrate_bridge.bin` (or `deskstrate_bridge.bin` from a release). It sends the image in
UPDATE reports (`docs/usb-hid.md`), the bridge checks it is a valid bridge image, and it
restarts into it; its usual rollback still applies. It runs beside the daemon. The bridge
still pulls the latest GitHub release on its own, so any other build gets replaced at its
next check (it installs whenever its version differs from the release).

The keyboard's Fn+knob (while the keyboard is on the PC) changes the Mac's volume,
and it follows the desk's sleep over DDC (above). `deskstrate-host --ddc-list` shows each external display's input and
power over DDC; `--ddc standby` / `--ddc on` try it by hand. DDC on Apple Silicon uses the
private IOAVService calls, as MonitorControl does.
To get macOS's own volume steps and HUD, add `deskstrate-host` under System
Settings > Privacy & Security > Accessibility; without that it sets the output's
volume directly in 1/16 steps, with no HUD. An output with no software volume (some
USB DACs: the volume keys are greyed out) can't be changed either way.

macOS ties that permission to the binary's signature. `make cert` (once; it asks for your
password to trust the certificate) creates a self-signed "Deskstrate Host Signing"
certificate in the login keychain, and every build is then signed with it, so the
permission survives rebuilds. Without it the build is ad-hoc signed, looks like a new app
each time, and needs removing (−) and re-adding in Accessibility after every
`make install`; switching the old entry off and on isn't enough.

Building it on the Mac (rather than downloading the CI artifact) avoids
Gatekeeper quarantine on an unsigned binary.
