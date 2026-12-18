# Board inventory

Every dev board has a short ID, marked on the board itself. The letter says the
type and the number tells boards of that type apart. Match a board by its MAC (or,
for an RP2350, its unique flash ID), never by COM number: Windows reassigns those.

## Where the ID goes

- **A (main):** the top face of the USB-C shell, in fine paint pen with clear
  varnish over it. It stays visible once a board is on headers or soldered down.
- **B (backup):** the back. On the blue S3-Zero, the bare patch right of the small
  pad row; on the black Super Mini, the white silkscreen label box. Keep pens off
  the pads, buttons and the antenna.

## Types

| Letter | Board | Chip / memory | Onboard RGB | Headers | Notes |
| --- | --- | --- | --- | --- | --- |
| Z | diymore "ESP32-S3 Mini", blue, a copy of Waveshare's ESP32-S3-Zero | S3FH4R2: 4 MB flash, 2 MB PSRAM | WS2812, GPIO 21 | soldered | ME6217 800 mA LDO, pads 14-16 underneath |
| S | diymore ESP32-S3 Super Mini, black, HW-747 V0.0.2 | 4 MB flash, 2 MB PSRAM (per the listing) | WS2812, GPIO 48 | none (pads only) | Li-ion charger (B+/B- pads, BAT LED blinks with no battery), GPIO 33-48 pads underneath |
| X | Seeed XIAO ESP32-S3 Plus | 16 MB flash, 8 MB PSRAM | none | n/a (soldered into the keyboard) | external antenna |
| F | Adafruit Feather ESP32-S3 TFT | 4 MB flash, 2 MB PSRAM | NeoPixel | soldered | built-in 240x135 TFT |
| R | Waveshare RP2350-Zero | RP2350, 2 MB flash | WS2812 | none (bought without) | USB-C |

Z and S boards have the same GPIO numbers but different edge layouts: wire them
by the printed labels, not by position.

## Boards

| ID | Type | MAC | Role / firmware | Status |
| --- | --- | --- | --- | --- |
| Z1 | S3-Zero | `ac:27:6e:cb:3f:54` | Core (`deskstrate`, `firmware/core`) | in use |
| Z2 | S3-Zero | `ac:27:6e:cb:2c:d8` | `esp-bench` (`firmware/bench`; speaker-side bench tests) | in use |
| Z3 | S3-Zero | not read yet | spare | unopened |
| S1 | Super Mini | `d4:05:92:4b:67:d0` | Mac bridge (`deskstrate-bridge`, `firmware/bridge`) | in use |
| S2 | Super Mini | not read yet | spare | unopened |
| S3 | Super Mini | not read yet | spare | unopened |
| X1 | XIAO S3 Plus | `44:b1:76:ae:9c:28` | Keyboard ESP (`deskstrate-kb`, `firmware/kb`) | soldered into the keyboard |
| F1 | Feather S3 TFT | `f4:12:fa:59:79:bc` | Deck (`firmware/deck`) | in use |
| R1 | RP2350-Zero | not read yet | sub's USB audio board (planned) | in the post |
| R2 | RP2350-Zero | not read yet | spare | in the post |
| R3 | RP2350-Zero | not read yet | spare | in the post |

Read an ESP32's MAC with `esptool.py --port COMx --after watchdog_reset read_mac`
(`flash_id` also reports flash size). A board on Wi-Fi also shows up in `arp -a`.
Fill in a row when a spare is first plugged in, and mark the board then.
