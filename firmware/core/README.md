# Deskstrate core

The core is the hidden central box and the source of truth. It runs headless,
switches both monitors over DDC/CI and both USB hubs over SWD, and serves the
deck and host daemons over UDP (`kvm_proto`, port 18200). Hostname:
`deskstrate`.

It joins Wi-Fi, polls both monitors (DDC/CI) and both hubs (SWD), switches them on
request, holds the desk's sleep, and serves a web UI at
`https://core.deskstrate.nogsnet.com/` (`http://deskstrate.local/` redirects there;
recent log at `/api/log`). It updates itself from GitHub releases. `kvm_proto` and the
web API are unauthenticated by design (apart from the OTA push): keep the core on the
trusted LAN and never forward their ports.

## Missing hardware

Any of the two monitors and two hubs can be absent (not cabled, powered off, or
not wired yet). It shows as "not connected" in the web UI, as `^` (a monitor; `~` while the desk is asleep) or `-` (a hub) in `STATE`, and is retried
every 15 s, so it is picked up when it appears without a reboot. Switching an
absent device fails with HTTP 409 from the web API, and is skipped over UDP.

Monitors are matched to left/right by EDID serial, re-read whenever a monitor
reappears. Until a serial has been read, bus order is assumed (DDC1 = left), but
a bus already identified as one monitor never stands in for the other.

Hub switches are read back: the core polls a switching hub every 200 ms and, if the
hub is idle but still on the old port 1.5 s after a write, writes it again (up to 3
writes, giving up after 8 s). A request while the hub is still carrying out the previous
switch is held and written once the hub is idle, rather than racing its firmware; the
latest request wins. One failed status read is retried (with a reconnect) before the hub
is marked offline.

## UDP (kvm_proto)

The core binds `KVM_PORT` (18200) and broadcasts a 15-byte ASCII `STATE` on every change
and every 2 s (`KVM_HEARTBEAT_MS`), e.g. `KS PMPM 42% ---`: "KS", then 4 slot bytes (left
monitor, right monitor, HID hub, media hub), then the PC's and the Mac's volume, each field
separated by a space. A monitor byte is the host on it (`P` PC/DP, `M`
Mac/USB-C, `G` guest/HDMI, `X` unreadable, `^` not connected), lower case while the
desk is asleep (`^` becomes `~`, so the sleep shows even with both monitors off); a hub
byte is its port (`P`, `M`, `1` guest 1, `2` guest 2) or `-` if not connected. Monitors
are left/right by EDID serial. The full table is in
`components/kvm_proto/include/kvm_proto.h`; a datagram of the wrong length, or with any
byte outside it, is dropped whole.

A volume field is `00%` to `99%`, `**%` for 100, `/` in place of `%` when muted, or `---`
when unknown. The hosts own their volume: each daemon reports its own with a `REQUEST`
(`KR ---- 42% ---`) on every change and every 10 s, and the core keeps the last report
and passes it on in `STATE`, dropping it to `---` after 30 s without one. A volume-only
request never sleeps or wakes the desk.

A `REQUEST` ("KR" + the same fields) is the state wanted; `-` bytes, and a monitor `X`, are
left alone. The core switches whatever differs, skips what's already there or not
connected, and sends its current `STATE` straight back to the requester (as well as
broadcasting any change). So `KR ---- --- ---` just asks for a `STATE`, and a repeated
request is harmless. A monitor in standby is woken to switch it.

Lower case is the desk's sleep, as asked for, not the monitors' power read back: a
request with a lower-case monitor byte (`KR xx-- --- ---`) puts the desk to sleep, and any
other request whose slots aren't all `-` wakes it. The core can't put a monitor showing DP or USB-C
into standby (a Dell ignores it from HDMI, where the core's DDC comes in), so the PC and
Mac daemons do that for their own input. The core does it for a monitor showing HDMI:
standby while asleep, and on once when the desk wakes. The flag survives an OTA or crash
(RTC memory) but not a power cut.

Unauthenticated: treat it as bench-only on a trusted LAN.

## Build

Board: diymore ESP32-S3 Mini (S3-Zero layout), env `s3_mini`. Chip is an
ESP32-S3FH4R2 (4MB flash, 2MB PSRAM); the partition table is in `partitions.csv`
(two OTA slots of 0x1F0000, `ota_0` / `ota_1`).

```
pio run -d firmware/core -t upload
pio run -d firmware/core -t menuconfig   # Deskstrate Wi-Fi / Deskstrate core
```

Wi-Fi credentials and the OTA token are stored in the core's NVS. A build with
them set in `sdkconfig.s3_mini` (gitignored, never commit it) writes them there;
a build with them blank, like CI's, keeps the stored ones. So a new board needs
one USB flash of a build with both set, and nothing after that does.

CI (`.github/workflows/firmware.yml`) builds core, deck and kb whenever their
sources change and publishes them as a release. Those images carry no secrets.

## OTA

Normally the core updates itself from GitHub releases (doorbell on UDP 18210, or
hourly; see Deployment in the top README and `components/ota_pull`). `GET /api/ota`
shows the running slot, version, build time, state, whether a push token is set
(`auth`), and the last release check under `pull`. A local `-dirty` build is only
replaced by a doorbell, never by the hourly poll.

Bench only: to try a local build without a release, post the app image to the core
with the token (`CONFIG_DESKSTRATE_OTA_TOKEN`, menuconfig: Deskstrate core):

```
pio run -d firmware/core
curl -H "Authorization: Bearer $TOKEN" --data-binary @firmware/core/.pio/build/s3_mini/firmware.bin https://core.deskstrate.nogsnet.com/api/ota
```

It is written to the spare slot, checked (image header, chip, SHA-256) and the
core reboots into it.

Rollback is on: a new image boots in pending-verify and marks itself valid once
Wi-Fi has an IP and the web server is up. If it can't within 60 s, or crashes
first, the bootloader goes back to the previous image. Only app changes go over
the air; a new bootloader or partition table needs USB.

Uploads need the token: 401 without it, 403 if the core has none stored. The
rest of the web API is still unauthenticated, so keep the core LAN-only.

## Pins

Defined in `src/board_config.h`. VERIFIED on the wired core (2026-10-26); both
DDC buses confirmed by a monitor answering on them. The status LED is the board's own RGB LED
(colours: Status LED in the top README).

| Function | GPIO |
| --- | --- |
| DDC1 (monitor 1) SDA / SCL | GPIO11 / GPIO12 |
| DDC2 (monitor 2) SDA / SCL | GPIO10 / GPIO9 |
| HID hub (hub 1) SWCLK / SWDIO | GPIO1 / GPIO5 |
| Media hub (hub 2) SWCLK / SWDIO | GPIO6 / GPIO4 |
| Status LED (on-board WS2812) | GPIO21 |
| TDM BCLK (to every host link) | GPIO3 |
| TDM WS (to every host link) | GPIO2 |
| TDM data in (one wire shared by the host links) | GPIO7 |
| Never driven: on the breadboard's DDC shifter rails (GND, 3.3 V) | GPIO8, GPIO13 |
| Backplane UART TX (to every host link's RX) | GPIO43 (TX) |
| Backplane UART RX (from the host links' open-drain TX, internal pull-ups, no resistor) | GPIO44 (RX) |

DDC, per line: GPIO -> BSS138 LV, HV -> 4.7 k to 5 V -> 100 R -> HDMI pin 16
(SDA) / 15 (SCL); GND -> pin 17. Never power the shifter from HDMI pin 18.
Keep the two DDC buses separate (I2C_NUM_0 and I2C_NUM_1). ESP32-S3 GPIOs are
not 5 V tolerant.

## Bring-up options

menuconfig, Deskstrate core:

- `DESKSTRATE_DDC_TOGGLE_TEST` drives DDC1 SDA then SCL low/high for 3 s each at
  boot, so you can follow them with a meter before I2C starts.
- `DESKSTRATE_SWD_BRINGUP` logs each hub's SW-DP IDCODE and selection state once
  at boot. Read-only.

## Mixer

The core is the TDM master for the host links (`src/mixer.cpp`): 48 kHz, 4 x 32-bit slots,
24-bit audio, BCLK 6.144 MHz, Philips framing (WS low for slots 0-1, high for 2-3). The links
share one data wire: Mac in slots 0-1, PC in 2-3, each letting go of the wire outside its
slots. Each host's volume (its level in STATE, 0-100 % of the links' -96..0 dB range) is
applied in the mix; unknown = full level. The mix isn't sent anywhere yet (it will go to
the Speakers over USB).

At boot `src/pin_guard.cpp` checks each new breadboard pin before driving it (it must read
0 with only the pull-down and 1 with only the pull-up). A pin that is held instead is left
alone and its feature stays off; GPIO8 and GPIO13 are only read and reported. Results are
in `/api/log` under the `pins` tag.

## Backplane

The core polls the host links (`firmware/bridge`) over one shared UART, 115200 baud
(`components/backplane`, `src/backplane.cpp`). Every STATE it publishes also goes to the
links; a deck or keyboard `KV` step for the Mac or PC goes to that host's link; a
REQUEST in a link's answer is handled like one from UDP. Wiring: core TX (43) to every
link's backplane RX; every link's backplane TX to core RX (44), no resistor (the internal pull-ups hold it high);
common ground. With no links wired the core just logs nothing (a link that stops
answering for 1 s is logged as down).

