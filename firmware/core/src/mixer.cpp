#include "mixer.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "board_config.h"
#include "driver/gpio.h"
#include "driver/i2s_tdm.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace mixer {

namespace {

const char *TAG = "mixer";

constexpr uint32_t kRate = 48000;
constexpr size_t kSlots = 4;  // Mac L, Mac R, PC L, PC R
// The core runs a 100 Hz tick, so the loop works in 10 ms blocks.
constexpr size_t kFrames = kRate / 100;
constexpr size_t kSamples = kFrames * kSlots;
constexpr int kRangeDb = 96;  // the host links' volume range

i2s_chan_handle_t tdm_rx = nullptr;  // I2S0 RX, master

struct Input {
    std::atomic<int32_t> gain_q16{65536};
    int32_t peak = 0;
};
Input inputs[2];                          // kvm_level_host order: PC, Mac
constexpr size_t kFirstSlot[2] = {2, 0};  // PC in slots 2-3, Mac in 0-1

int32_t abs24(int32_t s) {
    const int32_t v = s >> 8;  // 24-bit audio sits in the top of the slot
    return v < 0 ? -v : v;
}

int dbfs(int32_t peak) { return peak > 0 ? static_cast<int>(lroundf(20.0f * log10f(peak / 8388607.0f))) : -999; }

void task(void *) {
    static int32_t buf[kSamples];
    static int32_t mix[kFrames * 2];
    int32_t mix_peak = 0;
    uint32_t frames = 0, gaps = 0;
    bool reported = false;
    for (int block = 1;; block++) {
        size_t got = 0;
        i2s_channel_read(tdm_rx, buf, sizeof buf, &got, 30);  // a 10 ms block, paced by our own clock
        if (got < sizeof buf) {
            gaps++;
            memset(reinterpret_cast<uint8_t *>(buf) + got, 0, sizeof buf - got);
        }
        frames += got / (kSlots * sizeof(int32_t));
        const int64_t g[2] = {inputs[0].gain_q16.load(std::memory_order_relaxed),
                              inputs[1].gain_q16.load(std::memory_order_relaxed)};
        for (size_t f = 0; f < kFrames; f++) {
            const int32_t *fr = buf + f * kSlots;
            for (size_t ch = 0; ch < 2; ch++) {
                int64_t v = 0;
                for (int h = 0; h < 2; h++) {
                    const int32_t s = fr[kFirstSlot[h] + ch];
                    const int32_t a = abs24(s);
                    if (a > inputs[h].peak) inputs[h].peak = a;
                    v += (static_cast<int64_t>(s) * g[h]) >> 16;
                }
                if (v > INT32_MAX) v = INT32_MAX;
                if (v < INT32_MIN) v = INT32_MIN;
                mix[f * 2 + ch] = static_cast<int32_t>(v);
                const int32_t a = abs24(mix[f * 2 + ch]);
                if (a > mix_peak) mix_peak = a;
            }
        }

        // Every 5 s while either host sends sound (and once after start, to show the
        // clocks run): frames per second, gaps and peaks.
        if (block % 500 == 0) {
            if (!reported || inputs[0].peak || inputs[1].peak) {
                ESP_LOGI(TAG, "TDM %u frames/s, %u gaps | Mac pk %d dB | PC pk %d dB | mix pk %d dB",
                         (unsigned)frames / 5, (unsigned)gaps, dbfs(inputs[1].peak), dbfs(inputs[0].peak),
                         dbfs(mix_peak));
                reported = true;
            }
            frames = gaps = 0;
            inputs[0].peak = inputs[1].peak = mix_peak = 0;
        }
    }
}

}  // namespace

esp_err_t start() {
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    cc.dma_desc_num = 6;
    cc.dma_frame_num = 240;  // 5 ms (3840 bytes) per descriptor
    ESP_RETURN_ON_ERROR(i2s_new_channel(&cc, nullptr, &tdm_rx), TAG, "I2S0");

    i2s_tdm_config_t cfg = {};
    cfg.clk_cfg = I2S_TDM_CLK_DEFAULT_CONFIG(kRate);
    cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_512;  // BCLK = MCLK / 4
    cfg.slot_cfg = I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO,
                                                       static_cast<i2s_tdm_slot_mask_t>(I2S_TDM_SLOT0 | I2S_TDM_SLOT1 |
                                                                                       I2S_TDM_SLOT2 | I2S_TDM_SLOT3));
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = board::kI2sBclk;
    cfg.gpio_cfg.ws = board::kI2sWs;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.din = board::kI2sTdmIn;
    ESP_RETURN_ON_ERROR(i2s_channel_init_tdm_mode(tdm_rx, &cfg), TAG, "TDM init");

    // Nothing driving the shared wire (no links, or between slots) reads as silence.
    gpio_pulldown_en(board::kI2sTdmIn);

    ESP_RETURN_ON_ERROR(i2s_channel_enable(tdm_rx), TAG, "I2S0 enable");
    if (xTaskCreatePinnedToCore(task, "mixer", 4096, nullptr, 10, nullptr, 1) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "TDM master 48 kHz x4 slots: BCLK %d WS %d, data in %d (Mac 0-1, PC 2-3)", board::kI2sBclk,
             board::kI2sWs, board::kI2sTdmIn);
    return ESP_OK;
}

void set_level(int host, int level, bool muted) {
    if (host < 0 || host > 1) return;
    int32_t g = 65536;
    if (muted) {
        g = 0;
    } else if (level >= 0) {
        const float db = -static_cast<float>(kRangeDb) * (100 - level) / 100.0f;
        g = static_cast<int32_t>(65536.0f * powf(10.0f, db / 20.0f) + 0.5f);
    }
    if (inputs[host].gain_q16.exchange(g) != g) {
        ESP_LOGI(TAG, "%s volume: %s", host ? "Mac" : "PC",
                 muted ? "muted" : level < 0 ? "unknown (full)" : "set");
    }
}

}  // namespace mixer
