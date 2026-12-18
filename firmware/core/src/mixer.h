// The brain's audio (today on the core): the TDM master for the host links. I2S0 drives
// BCLK and WS to every link and reads one shared data wire, on which each link sends
// its host's sound in its own slots: Mac 0-1, PC 2-3 (48 kHz, 4 x 32-bit slots, 24-bit
// audio, BCLK 6.144 MHz). A link lets go of the wire outside its slots.
//
// The host links send the host's sound at full scale and report the host's volume
// separately (kvm_proto level, 0-100 % of the link's -96..0 dB range), so the mix applies
// each host's volume here. A host whose volume isn't known plays at full level. The mix
// isn't sent anywhere yet: it will go to the Speakers over USB.
#pragma once

#include <cstdint>

#include "esp_err.h"

namespace mixer {

esp_err_t start();

// A host's volume from kvm_server: host 0 = PC, 1 = Mac (kvm_level_host); level 0-100,
// or -1 if not known.
void set_level(int host, int level, bool muted);

}  // namespace mixer
