#include "pin_guard.h"

#include "board_config.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

namespace pin_guard {

namespace {

const char *TAG = "pins";

// Reads `pin` as an input with only the pull-down, then only the pull-up.
void sample(gpio_num_t pin, int &with_down, int &with_up) {
    gpio_config_t c = {};
    c.pin_bit_mask = 1ULL << pin;
    c.mode = GPIO_MODE_INPUT;
    c.pull_down_en = GPIO_PULLDOWN_ENABLE;
    gpio_config(&c);
    esp_rom_delay_us(200);  // ~45k into a breadboard's tens of pF settles in a few us
    with_down = gpio_get_level(pin);
    gpio_pulldown_dis(pin);
    gpio_pullup_en(pin);
    esp_rom_delay_us(200);
    with_up = gpio_get_level(pin);
    gpio_pullup_dis(pin);  // leave it floating, as an input
}

}  // namespace

bool floating(gpio_num_t pin, const char *what) {
    int down, up;
    sample(pin, down, up);
    if (down == 0 && up == 1) {
        ESP_LOGI(TAG, "GPIO%d (%s) floats: OK to drive", pin, what);
        return true;
    }
    ESP_LOGE(TAG, "GPIO%d (%s) is held %s (reads %d with pull-down, %d with pull-up): NOT driving it", pin, what,
             down == up ? (down ? "HIGH" : "LOW") : "oddly", down, up);
    return false;
}

void report_railed() {
    for (gpio_num_t pin : board::kRailedPins) {
        int down, up;
        sample(pin, down, up);
        const char *state = down == 0 && up == 1 ? "floats (free now?)" : down == up ? (down ? "held HIGH" : "held LOW") : "odd";
        ESP_LOGI(TAG, "GPIO%d never driven: %s (pull-down %d, pull-up %d)", pin, state, down, up);
    }
}

}  // namespace pin_guard
