# sub_tone

Bench test for the sub's USB audio board: proves the RP2350-Zero and the PCM5100 (or
PCM5102) DAC breakout talk I2S before any USB audio firmware or the amp is involved.
It plays a 440 Hz tone at about -12 dBFS: 2 s left only, 2 s right only, 2 s both, repeating.

## Wiring

| RP2350-Zero | DAC breakout |
| --- | --- |
| 3V3 | VIN |
| GND | GND |
| GP2 | BCK |
| GP3 | WSEL (LRCK) |
| GP4 | DIN |

Leave the breakout's other pins (SCK, FMT, FLT, DEMP, XSMT) as they come: SCK grounded or
open makes the DAC derive its clock from BCK. Listen on the breakout's 3.5 mm jack with
headphones or a powered speaker (turn the volume down first).

## Flash

Hold BOOT on the Zero while plugging it in; it appears as a drive called `RP2350`. Copy
`sub_tone.uf2` onto it. It reboots and the tone starts. A serial terminal on its USB port
prints which channel is playing.

## Build

Needs the Pico SDK (2.1.1 or newer, which has the `waveshare_rp2350_zero` board) and
`arm-none-eabi-gcc`:

    cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk
    cmake --build build

Not built in CI, like the other bench tools.

## If there's no sound

- Silence: check BCK/WSEL aren't swapped (WSEL must be GP3, next to BCK on GP2) and that
  XSMT isn't pulled low.
- Left and right swapped: harmless here, but note it for the real firmware.
- Distorted or crackly: try headphones on the jack rather than a powered speaker, then
  check the GND wire.
