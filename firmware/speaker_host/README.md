# Speaker host

The speaker-side ESP32-S3. It owns the audio clock: the Mac bridge and the PCM1808
line-in ADC both run off it, so their streams stay in step with no resampling.

```
             MCLK 12.288 MHz, BCLK 3.072 MHz, WS 48 kHz (all driven by this board)
   PCM1808 ──DOUT──▶ line in ┐
                             ├─ mix ──▶ DAC (PCM5100), later USB to the speaker board
   bridge  ──GPIO 6─▶ Mac in ┘
```

- **I2S0, master:** drives MCLK, BCLK and WS. Reads the ADC, writes the mix.
- **I2S1, slave on the same BCLK/WS pins:** reads the bridge's data out.
- 48 kHz stereo, standard (Philips) I2S, 32-bit slots, 24-bit audio MSB-first.
- **Mix:** line in + Mac, clipped at full scale. The bridge sends the Mac's audio at full
  level; the Mac's volume is to be applied here (`audio::set_mac_gain_db`, 0 dB for now,
  until the volume reaches this board).

Every 5 s it logs each input's rate (expect 48000/s), short reads and peak, on the USB
serial console:

```
I (10000) speaker: mac 48000/s sh0 pk4194304 (-6 dB) | line 48000/s sh0 pk0 (-144 dB) | out 48000/s pk4194304
```

Not yet: Wi-Fi, OTA, the Mac's volume, USB out to the speaker board, CI.

## Pins (menuconfig: Deskstrate speaker host)

| GPIO | Signal | Goes to |
| --- | --- | --- |
| 4 | BCLK out | bridge GPIO 4, PCM1808 BCK, DAC BCK |
| 5 | WS out | bridge GPIO 5, PCM1808 LRCK, DAC LRCK |
| 6 | Mac audio in | bridge GPIO 6 (its data out) |
| 7 | line-in audio in | PCM1808 DOUT |
| 8 | MCLK out | PCM1808 SCKI |
| 9 | mix out | DAC DIN |

Plus a ground between every board. All 3.3 V logic.

**PCM1808:** slave mode (MD0 and MD1 low), I2S format (FMT low). Check the module's
supply: some want 5 V for the analogue side.

**PCM5100 DAC:** SCK to ground (it makes its own clock from BCK), XSMT high to unmute.

## Bench test with the bridge

The bench S3 Mini (`esp-bench`) can stand in for this board: wire its GPIO 4, 5 and 6 to
the bridge's GPIO 4, 5 and 6, plus ground. Flash it by cable (it has a COM port):

    pio run -d firmware/speaker_host -t upload --upload-port COMx

Play a 1 kHz tone at -6 dBFS to Deskstrate: the `mac` input should read 48000/s and
`pk4194304 (-6 dB)`, and the bridge's own stats should show `i2s ~48000`.
