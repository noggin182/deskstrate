// Speaker host: the speaker-side ESP (README.md). For now: the I2S clock master for the
// Mac bridge and the PCM1808 line-in, a mix of the two, and the mix out to an I2S DAC.
// Logs a level line every 5 s on the USB serial console.
#include <cmath>

#include "audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
const char *TAG = "speaker";

// dBFS of a 24-bit peak, rounded to a whole dB (the log line stays integers), -144 for silence.
int dbfs(int32_t peak) {
    if (peak <= 0) return -144;
    return static_cast<int>(lroundf(20.0f * log10f(static_cast<float>(peak) / 8388607.0f)));
}
}  // namespace

extern "C" void app_main(void) {
    const esp_err_t err = audio::start();
    if (err != ESP_OK) ESP_LOGE(TAG, "audio: %s", esp_err_to_name(err));

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        const audio::Stats s = audio::stats();
        // frames/s per input (expect 48000), short reads, peak (24-bit units) and rough dBFS.
        ESP_LOGI(TAG, "mac %u/s sh%u pk%d (%d dB) | line %u/s sh%u pk%d (%d dB) | out %u/s pk%d",
                 (unsigned)s.mac.frames / 5, (unsigned)s.mac.timeouts, (int)s.mac.peak, dbfs(s.mac.peak),
                 (unsigned)s.line.frames / 5, (unsigned)s.line.timeouts, (int)s.line.peak, dbfs(s.line.peak),
                 (unsigned)s.played / 5, (int)s.peak);
    }
}
