// kvm_proto between the brain and this host link, over whichever transport is up: the
// backplane (backplane.h) when the brain is polling, else UDP on Wi-Fi (udp.h).
//   - a STATE from the brain goes to the host as a STATE report (usb.h);
//   - a VOLUME step for this host ("KV M+") becomes a Consumer Control key press, so the
//     host changes its own volume, with its own HUD;
//   - a REQUEST report from the host goes to the brain.
// The link also reports the host's volume for the Deskstrate speaker ("KR ---- --- 42%"),
// but only while the host's daemon isn't: the daemon reads the host's actual output,
// which may be another device, so its reports win. See report_level().
#pragma once

#include <cstddef>

#include "kvm_proto.h"

namespace kvm_link {

// A kvm_proto message from the brain (either transport).
void on_message(const uint8_t *buf, size_t n);

// A REQUEST from the host.
void send_request(const kvm_msg_t &request);

// Call every 100 ms: reports the Deskstrate speaker's volume to the brain when it changes
// and every KVM_LEVEL_REPORT_MS, unless the daemon has reported within KVM_LEVEL_EXPIRE_MS.
void report_level();

}  // namespace kvm_link
