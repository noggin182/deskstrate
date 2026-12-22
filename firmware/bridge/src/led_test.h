// Bench test for the speaker LED boards (hardware/speaker-led-board): a rainbow on the
// pixels wired to CONFIG_DESKSTRATE_BRIDGE_LED_TEST_GPIO. Only in the led_test build.
#pragma once

#include "esp_err.h"

namespace led_test {

// Starts the test pattern, and the BOOT button's "hold 3 s for the previous firmware".
esp_err_t start();

// Restarts into the firmware this test replaced, as holding BOOT does.
void previous_firmware();

}  // namespace led_test
