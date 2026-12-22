# bridge: the Mac's Deskstrate device

An ESP32-S3 Super Mini (HW-747) plugged into the Mac's dock, hostname `deskstrate-bridge`.
It is the first "Deskstrate" host device (`1209:0001`, `docs/usb-ids.md`): the Mac sees
a USB speaker plus HID, the same as it will see the core rev 2 later. The Mac is on a
work VPN that lets LAN broadcasts in but nothing out, so its daemon (`host/mac`) never
touches the network: it swaps HID reports with this board, and the board passes them to
and from `kvm_proto` on UDP 18200 over Wi-Fi.

- **USB:** TinyUSB on the S3's USB OTG port. One composite device, product "Deskstrate",
  serial number = the board's MAC, `bcdDevice` 0x0101 (hardware 01 = bridge, protocol 1):
  - **Speaker:** USB Audio Class 1, 48 kHz 24-bit stereo, with volume (-96 to 0 dB by
    default; menuconfig, Deskstrate bridge) and mute. macOS
    shows it as an output called "Deskstrate". The bridge does not apply its volume: the
    stream goes out at full resolution and the volume (dB) is reported separately.
  - **Consumer Control** (report 1): volume up/down and mute keys, so the Mac's own volume
    and HUD move.
  - **Vendor HID** (usage page 0xFF44): STATE, REQUEST, LOG, IDENTIFY and firmware update
    reports, all in `docs/usb-hid.md` and `components/ds_hid`.
- **I2S out:** the Mac's sound, 48 kHz 24-bit stereo, standard (Philips) I2S with 32-bit slots
  (24-bit data MSB-first, low byte 0).
  The bridge is the **slave** (the speaker-side ESP drives the clocks): GPIO 4 BCLK,
  5 WS, 6 data out. With no clock it logs that once and drops the audio. For bench tests,
  menuconfig, Deskstrate bridge, "I2S master" makes it drive BCLK/WS (and MCLK on
  GPIO 7) itself, for a DAC such as a PCM5100 straight on the bridge.
- **UDP to HID:** the core's `KS` broadcasts go to the Mac as STATE reports. The
  keyboard's `KV` volume steps for the Mac become Consumer Control key presses.
- **HID to UDP:** REQUEST reports from the Mac go out as `KR` broadcasts to
  255.255.255.255:18200.
- **The Mac's level:** the daemon reports the Mac's volume in its REQUESTs. If the daemon
  is silent (not installed, or an older one) the bridge reports the speaker's own volume
  instead.
- **Logs:** ESP_LOG goes to the Mac as LOG reports (the daemon copies them into host.log
  as `bridge: ...`) and to the UART pins (TX GPIO43, 115200). There is no USB serial
  port any more: the S3's USB Serial/JTAG shares the USB pins with TinyUSB.
- **Wi-Fi power save is off** (it's on USB power), so broadcasts aren't held for the
  router's DTIM beacon.
- **Updates:**
  - From GitHub releases like the other boards (`components/ota_pull`): 2 minutes after
    boot, hourly, or on a doorbell (UDP 18213).
  - Over its USB cable from the Mac, with no button:
    `host/mac/build/deskstrate-host --update deskstrate_bridge.bin` (from a release, or `firmware/bridge/build/`) (`host/README.md`). The image
    goes in UPDATE reports, the bridge checks it is a valid bridge image, then restarts
    into it. The next release check replaces any build that isn't the latest release.
  - Over its USB cable from any PC (the bench PC included): `tools/ds_hid.py update
    deskstrate_bridge.bin` (needs `pip install hidapi`). `ds_hid.py log` shows its log
    and STATE reports, `ds_hid.py identify` its build.
  - Either way the new image must get back on Wi-Fi and reach the updater, or it rolls
    back.
- **Status LED:** the Super Mini's WS2812 on GPIO48, with the usual colours (README.md,
  Status LED). menuconfig, Deskstrate bridge, for another board.

## Flashing it with esptool

With TinyUSB running, the board has no serial port for esptool. To flash it by cable
(the first time, or if an update broke USB and Wi-Fi together): hold **BOOT** while
plugging it in, which starts the ROM bootloader with its USB Serial/JTAG port. Find that
port by MAC (CLAUDE.md), then
`pio run -d firmware/bridge -t upload --upload-port COMx` and replug it.

## LED test (bench)

`pio run -d firmware/bridge -e led_test` builds a test for the speaker LED boards
(`hardware/speaker-led-board`) instead of the bridge, for a blue S3-Zero. Wire the LED board's
5V to 5V, GND to GND and DIN to pin 13. The edge LEDs
are two halves in colours 90 degrees apart, turning round the ring as the colours drift. The centre one
matches one half and swings to the other's colour on each beat (simulated, there is no audio).
The onboard LED shows the first half's colour.
It drives a speaker board's 7 pixels; set 9 in menuconfig for the sub.

A board already running the bridge takes it over USB, with no button:
`tools/ds_hid.py update firmware/bridge/.pio/build/led_test/firmware.bin`. The test has no
Wi-Fi or self-update, so it stays until replaced the same way, or hold BOOT for 3 s to go
back to the image it replaced (loading a second test overwrites the bridge firmware).

## Bring-up

1. Flash it once by cable, as above. The spare Super Mini ran the kb firmware before, so
   its Wi-Fi is already in NVS. A fresh board needs Wi-Fi set once in `-t menuconfig`,
   Deskstrate Wi-Fi.
2. Install the current daemon on the Mac first (`./mac-install.sh`), so it knows the HID
   bridge.
3. Plug the bridge into the Mac's dock (not a switched hub port). host.log should show
   `docked: HID bridge <MAC> (hw 1, protocol 1, build-…)`, then STATE lines and the
   bridge's own log lines.
4. The Mac's Sound settings list "Deskstrate" as an output. Play something with the
   speaker-side ESP connected and listen; the bridge logs when the I2S clock appears.
5. Fn+knob on the keyboard (while the keyboard is on the PC) moves the Mac's volume HUD.
6. Undock: host.log shows `undocked: …` and stays quiet; the deck's Mac row goes empty
   within 30 s.
