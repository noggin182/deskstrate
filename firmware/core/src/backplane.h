// The brain's end of the backplane (components/backplane/include/backplane_proto.h): a
// UART shared by the host links (firmware/bridge). The brain polls each host link in
// turn; a link answers only when polled, so they never talk over each other.
//   - every STATE the core publishes goes to all links (kvm_server.h);
//   - a VOLUME step for a host (from the deck or keyboard) goes to that host's link;
//   - a REQUEST in a link's answer (the host's own, or its volume report) goes to
//     kvm_server, as one from UDP would.
#pragma once

#include "kvm_proto.h"

namespace backplane {

// Starts the UART (board::kBackplaneTx / kBackplaneRx) and the polling task.
void start();

// Queues a message for the links: a STATE to all, a VOLUME to its host's link.
void send(const kvm_msg_t &m);

}  // namespace backplane
