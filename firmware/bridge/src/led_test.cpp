#include "led_test.h"

#include <cmath>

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
// Peak drive. The SK6805 is about 5 mA per colour at full, so USB power is no limit, but the
// board is tiny and sits in a closed cap (80 C maximum): keep them all well below full.
constexpr float kEdgeLevel = 0.4f;
constexpr float kCentreLevel = 0.0f;     // off, to compare; 0.5 brings the beat back (more washes the edge out)
constexpr float kGamma = 2.2f;
constexpr int kFrameMs = 10;
constexpr int kLapMs = 32000;            // the colours' drift round the whole colour wheel
constexpr int kTurnMs = 4000;            // the split's turn round the ring (kLapMs is a multiple)
constexpr float kRad = 3.14159265f / 180.0f;
constexpr float kApart = 90.0f;          // degrees of hue between the halves; opposites blend to white
constexpr float kFadeDeg = 35.0f;        // a pixel fades within this angle of the split
constexpr int kBeatMs = 1500;            // 40 bpm
constexpr int kSwingMs = 40;             // the centre's hue swinging to the other half's
constexpr float kDecayMs = 110.0f;       // and easing back
constexpr int kHoldMs = 3000;

led_strip_handle_t ring = nullptr;
led_strip_handle_t onboard = nullptr;  // shows the first half's colour

struct Rgb {
    float r, g, b;  // 0-1, before gamma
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

// Shows one frame, then goes back to the firmware in the other OTA slot (what was running
// before this test was sent over USB) if BOOT has been held for 3 s.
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
    ESP_LOGI(TAG, "back to the previous firmware");
    led_strip_clear(ring);
    if (onboard) led_strip_clear(onboard);
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}

void set(led_strip_handle_t strip, int i, Rgb c, float level) {
    auto out = [level](float v) { return static_cast<uint32_t>(powf(v, kGamma) * level * 255.0f + 0.5f); };
    led_strip_set_pixel(strip, i, out(c.r), out(c.g), out(c.b));
}

// A fully saturated hue, in degrees.
Rgb wheel(float hue) {
    hue = fmodf(hue, 360.0f) / 60.0f;
    const float x = hue - floorf(hue);
    switch (static_cast<int>(hue)) {
        case 0: return {1, x, 0};
        case 1: return {1 - x, 1, 0};
        case 2: return {0, 1, x};
        case 3: return {0, 1 - x, 1};
        case 4: return {x, 0, 1};
        default: return {1, 0, 1 - x};
    }
}

// The edge is two halves kApart in hue, turning clockwise (seen from the LED side) while
// the hues drift. A pixel fades out as the split reaches it and back in with the other
// colour, so the turn looks smooth on few pixels and the hues never mix to white. The centre
// pixel, last in the chain, is always lit in one half's hue; on each beat it swings round
// the wheel to the other's and eases back. Simulated: nothing listens to any audio.
void task(void *) {
    constexpr int kEdge = kPixels - 1;
    const float full = sinf(kFadeDeg * kRad);
    int t = 0, beat = 0;
    for (;;) {
        const float hue = 360.0f * t / kLapMs;
        const float turn = 360.0f * (t % kTurnMs) / kTurnMs;
        for (int i = 0; i < kEdge; i++) {
            // 0 at the split, positive in one half, negative in the other.
            const float side = sinf((i * 360.0f / kEdge - turn) * kRad) / full;
            set(ring, i, wheel(side > 0 ? hue : hue + kApart), kEdgeLevel * fminf(fabsf(side), 1.0f));
        }
        const float swing = beat < kSwingMs ? static_cast<float>(beat) / kSwingMs : expf(-(beat - kSwingMs) / kDecayMs);
        set(ring, kEdge, wheel(hue + kApart * swing), kCentreLevel);
        if (onboard) set(onboard, 0, wheel(hue), 0.2f);  // the first half's colour
        show();
        t = (t + kFrameMs) % kLapMs;
        beat = (beat + kFrameMs) % kBeatMs;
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
