// kvm_proto server: the core's side of the wire format in components/kvm_proto, on UDP and
// (to the host links) on the backplane.
// Broadcasts STATE (monitors, hubs and the hosts' reported volumes) on every change and
// every KVM_HEARTBEAT_MS, and carries out REQUESTs (the state wanted, or a host's volume
// report) from the deck, keyboard and hosts, answering each with the current STATE. Unauthenticated: trusts the LAN.
#pragma once

#include "kvm_proto.h"

namespace kvm_server {

// Starts the UDP task on KVM_PORT. Sends simply fail until Wi-Fi is up.
void start();

// A REQUEST from a host link on the backplane (backplane.h), handled like one from UDP.
// Safe from any task.
void submit(const kvm_msg_t &req);

}  // namespace kvm_server
