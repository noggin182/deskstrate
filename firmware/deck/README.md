# Deskstrate deck

The deck is the desk unit: an Adafruit Feather ESP32-S3 TFT with two NeoKey
FeatherWings. It is a client of the core (`firmware/core`), which owns all
switching state.

Build and flash with `pio run -d firmware/deck -t upload`.

The deck has two OTA slots and rollback, and updates itself from GitHub releases
(doorbell on UDP 18211, or hourly; see Deployment in the top README).
It has no push endpoint: USB is the fallback. A new image is confirmed once the
UI is up and Wi-Fi has an IP, otherwise it rolls back. While it downloads an update the
screen shows "Updating" with a progress bar, then "Restarting" with a spinning
ring for 1.5 s before it reboots (also before a rollback). At boot the screen
comes up first, showing "Starting up", so it never holds the old image.

## Networking

The deck joins a 2.4 GHz Wi-Fi network in station mode with the DHCP hostname
`deskstrate-deck`. The Wi-Fi credentials live in the deck's NVS. To provision a
new board (or one whose NVS was erased), set the SSID and password with
PlatformIO's `menuconfig` target (`pio run -d firmware/deck -t menuconfig`)
under **Deskstrate Wi-Fi** and flash once. After that, builds with them blank
(fresh checkouts, CI) keep using the stored ones. The local
`firmware/deck/sdkconfig.adafruit_feather_esp32s3_tft` is gitignored; do not
commit Wi-Fi credentials.

The ESP-IDF console is routed over the Feather's native USB Serial/JTAG port,
so `printf()` and ESP-IDF log messages appear in PlatformIO's monitor on that
USB port (115200 baud).

The deck is a `kvm_proto` client of the core on UDP port 18200
(`KVM_PORT`). It renders every `STATE` the core broadcasts and sends each key
press to the core as one `REQUEST` carrying the whole state it wants (to the
sender of the last `STATE`, or broadcast until one has been seen). UDP can drop
a packet, so the deck resends the request every 300 ms until a `STATE` shows it,
for up to 3 s; a repeat is harmless because a request is the state wanted, not a
step. Packets are unauthenticated. Until a `STATE` arrives (at boot, or after
10 s of silence) it sends an empty request (`KR ---- --- ---`) once a second; the
core answers every request with its current `STATE`, so the screen fills in as
soon as Wi-Fi is up.

UDP broadcast only reaches the local network, and router client isolation can
block it.

The NeoKey switches use Feather D5 (top left), D6 (bottom left), D10 (top right),
and D11 (bottom right), configured as active-low inputs with internal pull-ups.
The four chained NeoPixels share D9; what they show is described under Status
screen and controls.

The Feather's built-in NeoPixel (GPIO33) is the status LED: see Status LED in the
top README. It turns bright orange when no `STATE` has come from the core for 10 s. While the desk
is asleep it shows its colour at 1/16 of the usual brightness.

## Web page: live mirror

`https://deck.deskstrate.nogsnet.com/` (or `http://deskstrate-deck.local/` until it has a
certificate) shows the TFT and the four key lights live, pixel for pixel (`src/web.cpp`,
`src/mirror.cpp`). It is view only. The page opens a WebSocket at `/ws`; each region LVGL
flushes to the panel is also copied into a shadow of the screen, and a sender task sends
the changed rectangle at most 20 times a second as raw RGB565. A slow viewer gets
redraws merged rather than queued, so the TFT never waits for the network. The key
colours (the bytes sent to the NeoPixels) and the backlight level go as a small JSON
frame when they change, so the page dims when the desk sleeps.

The shadow screen takes about 72 KB of internal RAM (there is no PSRAM), allocated
only while someone is watching and freed when the last viewer leaves. At most two
viewers at once. `GET /api/status` shows free RAM, the lowest it has been, and the
viewer count; the boot log prints free RAM once the page is up.

`GET /api/screen.bmp` is a one-off snapshot of the screen as a 135 x 240 24-bit BMP, e.g.
`curl -o deck.bmp http://deskstrate-deck.local/api/screen.bmp`. It borrows the shadow
screen (so it needs the same RAM, freed again straight after), has LVGL redraw the whole
screen into it, then sends it; it works with nobody watching. One at a time; a busy or
out-of-RAM deck answers 503. The key lights and backlight level aren't in it.

HTTPS is the shared `components/web_tls`, as on the core and kb. One-time setup: a DHCP
reservation and an A record `deck.deskstrate` for the deck, then commit its CSR
(`tls/README.md`).

## Status screen and controls

The TFT status screen is portrait (135 x 240). Its routing diagram shows the
host routed to each monitor (PC, Mac, Guest 3, or Guest 4) and the assigned
host for each hub. USB-C, DP, and HDMI remain internal monitor input state and
are represented by input-specific icons inside each monitor: the Apple logo
for USB-C, the Windows logo for DP, and an HDMI connector for HDMI. The logos are
anti-aliased alpha masks tinted on the device (`src/icons.h`), rendered from
`icons/*.svg` by `tools/render_icons.py`; rerun it after changing an SVG or size.
Matching monitor-to-hub assignments are shown with routes; mismatched
assignments remain unconnected. Hub names are represented by keyboard and
camera icons rather than labels. The VOLUME card shows the PC's and the Mac's volume from
the core's `STATE` (each host reports its own): per host its logo (Windows, Apple; small
renders, `icons/windows_small.svg` redraws the Windows logo on a 13 px grid), a speaker icon
and a bar; muted
shows the speaker with a slash through it (a gap cut around the slash) and the bar dimmed, and unknown (`---`: no report for 30 s)
a dimmed speaker with an empty bar. The diagram shows the state reported by the core. Until
the first `STATE` arrives, and whenever none has come for 10 s, a spinner
covers the screen ("Waiting for the core" / "Lost the core") so the deck never
shows a state it hasn't been told.

The HDMI input on Monitor 1 is Guest 3; HDMI on Monitor 2 is Guest 4. Hub 1
carries the mouse and keyboard; Hub 2 carries the webcam and headset. The
keyboard and camera icons use a joint, split, or split-and-swapped layout:
they are grouped around a slash when assigned to the same host; otherwise
they sit under opposite monitor columns. Use the split-and-swapped layout if
the camera host matches Monitor 1, or if Monitor 1 matches neither hub and
the keyboard host matches Monitor 2. When both monitors and both hubs share a
host, each monitor has its own short drop into the shared bus. The shared bus
sits higher when both monitors match than when only one does. Matching
monitor and hub routes are connected; other routes remain unconnected. Route
connectors leave a four-pixel gap before the monitors and hub icons, and
resume four pixels below each hub icon. PC is orange, Mac is blue, and the
guest hosts are purple and coral. Host labels appear below the hub icons,
including guest numbers. Volume is planned for PC and Mac only and depends on
a companion app running on those hosts.

The keys ask the core to switch (`src/controls.h`; what each one asks for is in
`components/kvm_controls`, shared with the keyboard's Fn keys). Split mode is not stored on
the deck: it is whenever the two monitors show different hosts.

| Keys | Outside split mode | In split mode |
| --- | --- | --- |
| Bottom left | everything (both monitors, both hubs) to the PC | keyboard/mouse hub to the left screen's host |
| Bottom right | everything to the Mac | keyboard/mouse hub to the right screen's host |
| Hold top right, tap bottom left | split: PC left with the media hub, Mac right with the keyboard/mouse hub | same |
| Hold top left, tap bottom right | split: Mac left with the media hub, PC right with the keyboard/mouse hub | same |
| Tap top right | nothing | leave split: everything to the media hub's host |
| Tap top left | open the menu | open the menu |

Top keys act on release, and only when no bottom key was tapped while they were
held (and they were held under 1.5 s). Bottom keys act on press.

A monitor or hub the core reports as not connected is left out of every
request (the core would refuse it), and the menu shows it as `n/c`. On the
screen a disconnected monitor is drawn dim with a cross, a monitor in standby
with a power symbol, and a disconnected hub dim with `--` for its host and no
routes to it. In the debug code a missing monitor is `^` (`~` while the desk is asleep)
and a missing hub `-`.

In the menu (`src/menu.h`) top left is back, top right is select, and bottom
left/right move up/down. Its items set each monitor's input (DP, USB-C, HDMI)
and each hub's host (PC, Mac, Guest 3, Guest 4), swap the two screens, put the desk to sleep, set the key light level (High, Low, Off), and show or
hide the debug state code below. Both settings are kept in NVS.
The firmware version is shown at the bottom. The menu closes after 20 s without
a key press.

The key lights (`src/neokeys.h`) each animate a host in that host's screen
colour: the top keys show the host on the monitor above them (a slow, low
cool-white breath in standby), bottom left the keyboard/mouse hub's host and bottom right the media
hub's. A monitor or hub the core can't see breathes vivid red, on a logarithmic fade
with a high floor. The animation cycles through
a few hues close to the host's colour at a constant brightness: the PC's orange
drifts to yellow, the Mac's blue to azure and cyan, and the
guests through purples and corals. While a top key is held, the bottom key it
chords with pulses white. When what a key shows changes, it fades to the new
colour over about a third of a second. In the menu the keys show back (red), select (green) and up/down (white). Until
the first `STATE` arrives all four breathe amber. Each press flashes its key
white. Which NeoPixel sits under which key is set in `kPixelForKey` in
`src/neokeys.cpp`.

Across a restart (after an update, or a rollback) the key lights fade out over
about a second when the Restarting screen appears, so they are dark through the
reset, and fade back in over about a second once the new firmware's main loop runs.
That brightness fade is separate from what the keys show, so they fade up into the
amber breath and then crossfade to the hosts as usual. The TFT backlight does a
quick fade (a fifth of a second) out at the end of the Restarting screen and in
once the first frame is drawn at boot.

While the desk is asleep (standby in the core's `STATE`: the keyboard's Sleep key, or
Sleep in the menu) the deck dims: the TFT backlight fades to about 3%, the key lights to an
eighth of their level, and the status LED to 1/16. Any deck key press wakes the desk, and still does what it
normally does.

A debug code overlay (on by default; Debug code in the menu)
covers the volume panel to make states easy to report: it is the core's `STATE` bytes,
in a monospaced font (`src/font_mono_22.c`, JetBrains Mono),
exactly as they come over the wire (`components/kvm_proto/include/kvm_proto.h`), ordered
left monitor, right monitor, HID hub, media hub. Monitors are `P` (DP), `M` (USB-C),
`G` (HDMI), `X` (unreadable) or `^` (not connected), lower case while the desk is asleep
(`^` becomes `~`); hubs are `P`, `M`, `1` (guest 1) or `2` (guest 2), `-` if not
connected. For example, `MMPP` means both
monitors are on USB-C and both hubs are on the PC, and `mmPP` is the same asleep.
