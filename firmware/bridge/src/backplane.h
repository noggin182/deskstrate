// The host link's end of the backplane (components/backplane): a UART shared with the
// other host links, on which the brain polls each link by its host letter. This link
// answers only frames addressed to it, with one queued message (send()) or an empty frame,
// and its TX is open-drain so it lets go of the shared wire between answers.
#pragma once

#include "esp_err.h"
#include "kvm_proto.h"

namespace backplane {

// Starts the UART and its task. ESP_ERR_NOT_SUPPORTED if no pins are configured.
esp_err_t start();

// True while the brain is polling (a frame for us within the last 2 s).
bool active();

// Queues a message for the brain's next poll. Dropped if the queue is full.
void send(const kvm_msg_t &m);

}  // namespace backplane
