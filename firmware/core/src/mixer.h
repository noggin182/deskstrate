// The brain's audio (today on the core): the I2S master for the host links. I2S0 drives
// BCLK and WS, reads the Mac link's data and writes the mix to the DAC (a PCM5100, which
// clocks itself from BCLK). I2S1 is a slave on the same two clocks and reads the PC
// link's data. 48 kHz, standard (Philips) I2S, 32-bit slots, 24-bit audio.
//
// The host links send the host's sound at full scale and report the host's volume
// separately (kvm_proto level, 0-100 % of the link's -96..0 dB range), so the mix applies
// each host's volume here. A host whose volume isn't known plays at full level.
#pragma once

#include <cstdint>

#include "esp_err.h"

namespace mixer {

esp_err_t start();

// A host's volume from kvm_server: host 0 = PC, 1 = Mac (kvm_level_host); level 0-100,
// or -1 if not known.
void set_level(int host, int level, bool muted);

}  // namespace mixer
