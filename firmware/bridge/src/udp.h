// The LAN side of the bridge: UDP KVM_PORT (18200), kvm_proto's port. The bridge turns
// kvm_proto into the Mac's HID reports and back (docs/usb-hid.md):
//   - a STATE heard on the port goes to the Mac as a STATE report (usb.h);
//   - a VOLUME step for the Mac ("KV M+") becomes a Consumer Control key press, so macOS
//     changes its own volume, with its own HUD;
//   - a REQUEST report from the Mac goes out as one broadcast to 255.255.255.255:18200.
// Everything else on the port (REQUESTs from others, the PC's KV) is ignored.
//
// The bridge also reports the Mac's volume for the Deskstrate speaker ("KR ---- --- 42%"),
// but only while the Mac's daemon isn't: the daemon reads the Mac's actual output, which
// may be another device, so its reports win. See report_level().
#pragma once

#include "esp_err.h"
#include "kvm_proto.h"

namespace udp {

// Call once Wi-Fi has been started.
esp_err_t start();

// Broadcasts a REQUEST from the Mac.
void send_request(const kvm_msg_t &request);

// Call every 100 ms: reports the Deskstrate speaker's volume to the core when it changes
// and every KVM_LEVEL_REPORT_MS, unless the daemon has reported within KVM_LEVEL_EXPIRE_MS.
void report_level();

// Bench only: broadcasts one line of text to UDP 18299, so the stats can be read on the
// LAN while the HID LOG path is being debugged.
void bench_line(const char *text, size_t len);

}  // namespace udp
