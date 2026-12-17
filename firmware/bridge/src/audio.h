// The Mac's sound, out over I2S: what the Mac plays to the "Deskstrate" USB speaker
// (usb.h) goes out as standard I2S (Philips), 48 kHz, 16-bit stereo in 32-bit slots
// (BCLK = 64 x 48 kHz), with the Mac's volume and mute applied.
//
// Normally the bridge is the I2S SLAVE: the speaker-side ESP drives BCLK and WS for it
// and for its own ADC, so everything runs on one clock, and the USB feedback tells the
// Mac to follow that clock. With no clock coming in, nothing plays (the Mac's sound goes
// nowhere). menuconfig, Deskstrate bridge, can make the bridge the master for bench tests
// (BCLK and WS out, optional MCLK at 256 x 48 kHz).
#pragma once

#include <cstdint>

#include "esp_err.h"

namespace audio {

// Starts I2S and the task that moves audio from USB to I2S.
esp_err_t start();

// Bench counters since the last call: audio task loops, frames read from USB, frames
// taken by I2S, reads that came up short, loops spent filling up, and the peak sample.
struct Stats {
    uint32_t loops, frames, played, shorts, idle;
    int32_t peak;
};
Stats stats();

}  // namespace audio
