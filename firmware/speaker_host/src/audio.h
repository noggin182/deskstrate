// The speaker host's audio: one shared I2S clock, two inputs, one mixed output.
//
//   I2S0, master: drives MCLK (256 fs, 12.288 MHz), BCLK (64 fs) and WS (48 kHz).
//     RX = the PCM1808 line-in ADC; TX = the mix, to the DAC.
//   I2S1, slave on the same BCLK/WS pins: RX = the Mac bridge's data out.
//
// Everything is 48 kHz stereo, standard (Philips) I2S with 32-bit slots, 24-bit audio
// MSB-first. Both inputs run off our clock, so they stay in step with no resampling;
// the bridge's USB feedback makes the Mac follow it.
#pragma once

#include <cstdint>

#include "esp_err.h"

namespace audio {

esp_err_t start();

// Per-input counters since the last call (reset on read), for the 5 s log line.
struct Input {
    uint32_t frames;    // frames read
    uint32_t timeouts;  // 1 ms reads that came back short
    int32_t peak;       // largest |sample|, 24-bit units (8388607 = full scale)
};
struct Stats {
    Input mac, line;
    uint32_t played;  // frames written to the DAC
    int32_t peak;     // largest |sample| of the mix
};
Stats stats();

// Gain for the Mac's stream, in dB (0 = as sent, the default). The bridge sends the Mac's
// audio at full level; the Mac's volume is applied here, once it reaches this board.
void set_mac_gain_db(float db);

}  // namespace audio
