// The Wi-Fi transport for kvm_proto (kvm_link.h): UDP KVM_PORT (18200), the core's broadcasts.
// Used while the brain isn't polling over the backplane; once it is, UDP is ignored.
#pragma once

#include "esp_err.h"
#include "kvm_proto.h"

namespace udp {

// Call once Wi-Fi has been started.
esp_err_t start();

// Broadcasts a message to 255.255.255.255:18200. Dropped until start() has run.
void broadcast(const kvm_msg_t &m);

}  // namespace udp
