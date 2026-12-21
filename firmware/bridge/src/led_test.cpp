#include "led_test.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "sdkconfig.h"

namespace led_test {

namespace {

const char *TAG = "led_test";

constexpr gpio_num_t kDataGpio = static_cast<gpio_num_t>(CONFIG_DESKSTRATE_BRIDGE_LED_TEST_GPIO);
constexpr int kPixels = CONFIG_DESKSTRATE_BRIDGE_LED_TEST_PIXELS;
constexpr gpio_num_t kBootButton = GPIO_NUM_0;
constexpr uint32_t kLevel = 60;  // of 255: easy on the eyes, and ~9 pixels stay light on USB power
constexpr int kFrameMs = 20;
constexpr int kHoldMs = 3000;

led_strip_handle_t ring = nullptr;
led_strip_handle_t onboard = nullptr;  // shows the colour the ring should be

struct Rgb {
    uint32_t r, g, b;
};

esp_err_t new_strip(gpio_num_t gpio, int pixels, led_strip_handle_t *out) {
    led_strip_config_t strip = {};
    strip.strip_gpio_num = gpio;
    strip.max_leds = pixels;
    strip.led_model = LED_MODEL_WS2812;  // the SK6805-EC20 takes the same GRB data and timing
    led_strip_rmt_config_t rmt = {};
    rmt.resolution_hz = 10 * 1000 * 1000;
    return led_strip_new_rmt_device(&strip, &rmt, out);
}

// Shows one frame, then handles the BOOT button: held for 3 s, it goes back to the firmware
// in the other OTA slot (what was running before this test was sent over USB).
void show() {
    static int held_ms = 0;
    led_strip_refresh(ring);
    if (onboard) led_strip_refresh(onboard);
    vTaskDelay(pdMS_TO_TICKS(kFrameMs));
    held_ms = gpio_get_level(kBootButton) == 0 ? held_ms + kFrameMs : 0;
    if (held_ms != kHoldMs) return;
    const esp_err_t err = esp_ota_set_boot_partition(esp_ota_get_next_update_partition(nullptr));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "no previous firmware to go back to: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "BOOT held: back to the previous firmware");
    led_strip_clear(ring);
    if (onboard) led_strip_clear(onboard);
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}

void set(led_strip_handle_t strip, int i, Rgb c) {
    led_strip_set_pixel(strip, i, c.r * kLevel / 255, c.g * kLevel / 255, c.b * kLevel / 255);
}

// All pixels one colour; `only` >= 0 lights just that one.
void fill(Rgb c, int ms, int only = -1) {
    for (int i = 0; i < kPixels; i++) set(ring, i, only < 0 || only == i ? c : Rgb{0, 0, 0});
    if (onboard) set(onboard, 0, c);
    for (int t = 0; t < ms; t += kFrameMs) show();
}

// Hue 0-1535 round the colour wheel.
Rgb wheel(uint32_t hue) {
    hue %= 1536;
    const uint32_t x = hue % 256;
    switch (hue / 256) {
        case 0: return {255, x, 0};
        case 1: return {255 - x, 255, 0};
        case 2: return {0, 255, x};
        case 3: return {0, 255 - x, 255};
        case 4: return {x, 0, 255};
        default: return {255, 0, 255 - x};
    }
}

void task(void *) {
    for (;;) {
        ESP_LOGI(TAG, "red, green, blue, white");
        fill({255, 0, 0}, 1500);
        fill({0, 255, 0}, 1500);
        fill({0, 0, 255}, 1500);
        fill({255, 255, 255}, 1500);
        ESP_LOGI(TAG, "one at a time, in chain order (centre last)");
        for (int i = 0; i < kPixels; i++) fill({255, 255, 255}, 500, i);
        ESP_LOGI(TAG, "rainbow");
        for (uint32_t hue = 0; hue < 3 * 1536; hue += 12) {  // ~8 s
            for (int i = 0; i < kPixels; i++) set(ring, i, wheel(hue + i * 1536 / kPixels));
            if (onboard) set(onboard, 0, wheel(hue));
            show();
        }
    }
}

}  // namespace

esp_err_t start() {
    esp_err_t err = new_strip(kDataGpio, kPixels, &ring);
    if (err != ESP_OK) return err;
    if (CONFIG_DESKSTRATE_BRIDGE_LED_GPIO >= 0 &&
        new_strip(static_cast<gpio_num_t>(CONFIG_DESKSTRATE_BRIDGE_LED_GPIO), 1, &onboard) != ESP_OK) {
        onboard = nullptr;
    }
    gpio_config_t button = {};
    button.pin_bit_mask = 1ULL << kBootButton;
    button.mode = GPIO_MODE_INPUT;
    button.pull_up_en = GPIO_PULLUP_ENABLE;
    err = gpio_config(&button);
    if (err != ESP_OK) return err;
    ESP_LOGI(TAG, "%d pixels on GPIO %d", kPixels, (int)kDataGpio);
    return xTaskCreate(task, "led_test", 4096, nullptr, 2, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

}  // namespace led_test
