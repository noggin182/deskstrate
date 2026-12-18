# Board inventory

Every dev board has a short ID, marked on the board itself: E1, E2, ... for every
ESP32 board, whatever its type (numbered in the order they were bought), and RP1, RP2, ... for the RP2350s. Match a board by its MAC (or,
for an RP2350, its unique flash ID), never by COM number: Windows reassigns those.

## Where the ID goes

- **A (main):** the top face of the USB-C shell, in fine paint pen with clear
  varnish over it. It stays visible once a board is on headers or soldered down.
- **B (backup):** the back. On the blue S3-Zero, the bare patch right of the small
  pad row; on the black Super Mini, the white silkscreen label box. Keep pens off
  the pads, buttons and the antenna.

## Board types

| Type | Board | Chip / memory | Onboard RGB | Headers | Notes |
| --- | --- | --- | --- | --- | --- |
| S3-Zero (blue) | diymore "ESP32-S3 Mini", blue, a copy of Waveshare's ESP32-S3-Zero | S3FH4R2: 4 MB flash, 2 MB PSRAM | WS2812, GPIO 21 | soldered | ME6217 800 mA LDO, pads 14-16 underneath |
| Super Mini (black) | diymore ESP32-S3 Super Mini, black, HW-747 V0.0.2 | 4 MB flash, 2 MB PSRAM (per the listing) | WS2812, GPIO 48 | none (pads only) | Li-ion charger (B+/B- pads, BAT LED blinks with no battery), GPIO 33-48 pads underneath |
| XIAO S3 Plus | Seeed XIAO ESP32-S3 Plus | 16 MB flash, 8 MB PSRAM | none | n/a (soldered into the keyboard) | external antenna |
| Feather S3 TFT | Adafruit Feather ESP32-S3 TFT | 4 MB flash, 2 MB PSRAM | NeoPixel | soldered | built-in 240x135 TFT |
| RP2350-Zero | Waveshare RP2350-Zero | RP2350, 2 MB flash | WS2812 | none (bought without) | USB-C |

S3-Zero and Super Mini boards have the same GPIO numbers but different edge layouts: wire them
by the printed labels, not by position.

## Boards

| ID | Type | MAC | Role / firmware | Status |
| --- | --- | --- | --- | --- |
| E1 | Feather S3 TFT | `f4:12:fa:59:79:bc` | Deck (`firmware/deck`) | in use |
| E2 | S3-Zero | `ac:27:6e:cb:3f:54` | Today's core box (`deskstrate`, `firmware/core`); the 426 replaces it | in use |
| E3 | S3-Zero | `ac:27:6e:cb:2c:d8` | `esp-bench` (`firmware/bench`; bench tests) | in use |
| E4 | S3-Zero | not read yet | spare | unopened |
| E5 | Super Mini | `d4:05:92:4b:67:d0` | Mac host link prototype (`deskstrate-bridge`, `firmware/bridge`) | in use |
| E6 | Super Mini | not read yet | spare | unopened |
| E7 | Super Mini | not read yet | spare | unopened |
| E8 | XIAO S3 Plus | `44:b1:76:ae:9c:28` | Keyboard ESP (`deskstrate-kb`, `firmware/kb`) | soldered into the keyboard |
| RP1 | RP2350-Zero | not read yet | Deskstrate Speakers board (planned) | in the post |
| RP2 | RP2350-Zero | not read yet | spare | in the post |
| RP3 | RP2350-Zero | not read yet | spare | in the post |

Read an ESP32's MAC with `esptool.py --port COMx --after watchdog_reset read_mac`
(`flash_id` also reports flash size). A board on Wi-Fi also shows up in `arp -a`.
Fill in a row when a spare is first plugged in, and mark the board then.
