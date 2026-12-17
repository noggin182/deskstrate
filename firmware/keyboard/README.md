# Keyboard (Keychron Q3 Max)

QMK firmware for the Keychron Q3 Max, which gets an ESP32 inside it so the keyboard
can send Deskstrate requests itself. This folder holds only our additions. `build.sh`
fetches Keychron's QMK fork at a pinned commit into `.qmk/`, copies Keychron's stock
keymap plus `keymap/` in as a `deskstrate` keymap, and builds it, so everything else
behaves exactly like the stock firmware (VIA still works).

## Link to the ESP32

Two spare STM32F401 pins carry a framed UART to the ESP32 inside the keyboard
(`firmware/kb`); the format is in `components/kb_link_proto/include/kb_link_proto.h`,
which `build.sh` copies in. `keymap/kb_link.c` is this side of it.

| Pin | LQFP64 pin | Use |
| --- | --- | --- |
| PB12 | 33 (bottom of the right-hand row) | keyboard → ESP. No UART on this pin, so it is bit-banged at 57600 baud from the DWT cycle counter, with interrupts masked for each byte (~175 µs). Held high (idle) in cable mode with USB power, low otherwise: the ESP sleeps while it is low. |
| PA3 | 17 (left end of the bottom row) | ESP → keyboard: USART2 RX into a circular DMA buffer (DMA1 stream 5), read every matrix scan. |

The pin 1 mark is the chip's corner dimple by the white silkscreen dot; see the
annotated photo in the project files (keyboard/q3max-free-pins.jpg).

The keyboard sends a hello and then a status frame every 2 s (transport, USB power,
detected host OS, base layer, battery, link counters), which the ESP shows on its page.
A KVM key sends its action and resends it every 50 ms until the ESP acks it (5 tries).
Text the ESP sends comes straight back as "echo: ...", to test the link both ways.

## Licence

Our files here are MIT like the rest of the repo, but QMK and Keychron's fork are
GPL-2.0-or-later, so the built `.bin` (ours linked with theirs) is GPL-2.0-or-later as a
whole. Its source is this folder plus Keychron's fork at the commit `build.sh` pins.

## Build and flash

`./build.sh` builds the UK (ISO) board only. CI (`keyboard.yml`)
builds it too; pushes to `main` put the `.bin` and VIA JSON on the `keyboard` release. `build.sh` also patches one line of
Keychron's config: it scans only 9 of the RGB drivers' 12 phases, which leaves the Tab row
dark, so the build scans all 12.

It also patches `quantum/via.c` so that flashing keeps your keymap and macros. Stock VIA
stamps the EEPROM with the build date and resets the keymap and macros at boot when it
doesn't match, so every new build wiped them. `build.sh` uses the fixed
`VIA_EEPROM_DATE` instead. Bump it only when the stored layout changes (layer or macro
sizes, or a new `KEYCHRON_COMMIT` that moves things); that resets the keymap and macros
once. The settings live in one flash sector, and losing power while QMK rewrites it (it erases
the sector when its write log fills, often right after a macro save) still resets
everything, so the PC's daemon keeps backups and offers to restore them (host/README.md,
Keyboard backups).

Stock QMK also resets everything when you hold Esc while plugging in (bootmagic), before
it jumps to the bootloader. The keymap overrides `bootmagic_reset_eeprom()` so Esc only
enters the bootloader. That only holds once a firmware with the override is on the
keyboard: entering the bootloader with Esc from an older build (or Keychron's own
firmware) still resets everything, so use the reset button under the space bar then.

To flash: unplug, set the mode switch to Cable, hold Esc (or the reset button under the
space bar) while plugging in, then flash the `.bin` with QMK Toolbox or
`dfu-util -a 0 -d 0483:df11 -s 0x08000000:leave -D <file>.bin`. The STM32 bootloader
is in ROM, so a bad flash can always be redone, and Keychron's own firmware can be put
back the same way.

## KVM keys and VIA

`keymap/deskstrate_keys.h` adds KVM keys in the custom keycode slots after Keychron's own:

| Key | Does | Bind it to |
| --- | --- | --- |
| KVM_LEFT | Everything to the PC; in split mode, keyboard/mouse to the left screen's host (the deck's bottom-left key) | Fn+Left |
| KVM_RIGHT | Everything to the Mac; in split mode, keyboard/mouse to the right screen's host (the deck's bottom-right key) | Fn+Right |
| KVM_SPLIT | Enter split (the left monitor stays and keeps the media hub; the right monitor and the keyboard/mouse hub go to the other host) or leave it (everything follows the media hub) | Fn+Up |
| KVM_SWAP | Swap the monitors; the media hub stays with its screen | Fn+Down |
| KVM_OTHER_VOLD / VOLU | Volume down / up on whichever of PC and Mac doesn't have the keyboard | Fn+knob turn |
| KVM_OTHER_MUTE | Mute toggle on that host | Fn+knob press |
| KVM_SLEEP | Put the desk to sleep: the core marks the monitors standby, the PC and Mac put theirs into DDC standby, the deck dims. While the desk is asleep (whoever put it to sleep) the lighting is off, and any key press wakes it (and still reaches the host); Sleep itself toggles, so pressing it again just wakes the desk | Fn+Tab, say |

Each key sends only its action (`KR_KVM_ACTION`) to the ESP32, which works out what to
ask the core for from the core's latest state, with the same code as the deck
(`components/kvm_controls`); Sleep and the waking key press ask for standby on or off
(`kvm_proto.h`). The volume keys become a broadcast to the hosts' daemons instead, so they
need the daemons installed. That all works in cable mode with
USB power only: in wireless modes the ESP32 is asleep and the keys do nothing.

The bindings aren't in the default keymap: set them in VIA, on both Fn layers (Mac Fn
and Windows Fn, since the base layer follows the host). Fn+knob replaces Keychron's
backlight brightness there; that is still on Fn+W/S.

They are bound like any other key, so rebinding doesn't need a reflash. To see them by
name, use VIA rather than the Keychron Launcher (which only loads Keychron's own
definitions): open usevia.app in Chrome or Edge with the keyboard on a cable, turn on
Settings > Show Design tab, load `via/q3_max_iso_encoder_deskstrate.json` under Design, and the keys appear under Custom. The definitions are generated
by `via/make_via_json.py` from Keychron's `keyboard.json`, with the lighting menu
copied from the Launcher's own definition; rerun it if the keys change.

## Mac/Windows layout follows the host

On the cable, QMK's OS detection picks Keychron's Mac or Windows base layer each time
the keyboard enumerates, so it follows the hub when it switches hosts. On Bluetooth
and 2.4 GHz the switch on the back still decides. Flipping the switch while on the
cable takes effect until the next enumeration.
