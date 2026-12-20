# sub

Firmware for the speaker board in the sub: a Waveshare RP2350-Zero that shows up on a
computer (and later the core) as a USB sound card called **Deskstrate Speakers**, and
plays what it receives through a PCM5100 (or PCM5102) I2S DAC into the sub's amp.

- USB Audio Class 2 speaker: stereo, 48 kHz, 24-bit, asynchronous (the DAC's clock is the
  board's own; a feedback endpoint keeps the host in step). Works with Windows 10+, macOS
  and Linux without drivers.
- Volume and mute from the host are applied on the board (-96 to 0 dB, 0.5 dB steps).
- A vendor HID interface sends a status report (report 1, every 100 ms) for bench
  testing. Ring LED control will go here once its reports are designed.
- IDs: `1209:0003` (`DS_PID_SPEAKERS`), bcdDevice `0x0301` (hardware `03`, HID protocol
  `01`); see [docs/usb-ids.md](../../docs/usb-ids.md).

## Wiring

Same as the `sub_tone` bench test:

| RP2350-Zero | DAC breakout |
| --- | --- |
| 3V3 | VIN |
| GND | GND |
| GP2 | BCK |
| GP3 | WSEL (LRCK) |
| GP4 | DIN |

## Status light (the Zero's own RGB LED)

| Colour | Meaning |
| --- | --- |
| Dim red | Powered, no computer connected |
| Blue | Connected, nothing playing |
| Amber | A program opened the device; waiting for audio |
| Green | Playing |
| Off | Host asleep |

If red and green look swapped, the LED's colour order differs from what the code
assumes (`status_led.c`).

## Flash

Hold BOOT while plugging the Zero in; copy `sub.uf2` onto the `RP2350` drive.

## Build

Needs the Pico SDK 2.1.1+ with its TinyUSB submodule (`git submodule update --init
lib/tinyusb`) and `arm-none-eabi-gcc`:

    cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk
    cmake --build build

Not built in CI yet.

## Notes

- Windows caches a USB audio device's format by VID/PID/serial. If the descriptors change
  in a later build and Windows misbehaves, remove the device in Device Manager (with "show
  hidden devices") and plug it in again.
- The audio path: DMA ping-pongs 1 ms buffers into the PIO I2S program; each buffer's
  completion interrupt refills it from TinyUSB's FIFO. Playback starts once the FIFO is
  half full and goes back to waiting after an underrun (counted in the status report).
