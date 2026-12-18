// Boot-time pin self-test. Before the core drives a pin that is new on the breadboard,
// it checks that nothing else is driving it: with only the internal pull-down the pin
// must read 0, and with only the pull-up it must read 1. A pin that reads the same both
// ways is tied to something (a rail, another output), so the core leaves it alone and the
// feature that needed it stays off. The results go to the log (/api/log).
#pragma once

#include "driver/gpio.h"

namespace pin_guard {

// True if `pin` floats (safe to drive). Leaves it as an input with no pulls.
bool floating(gpio_num_t pin, const char *what);

// Checks the pins in board::kRailedPins, logs what they read and leaves them as plain
// inputs (no pulls), so nothing ever drives them.
void report_railed();

}  // namespace pin_guard
