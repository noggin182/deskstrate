#include "mixer.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "board_config.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/gpio_sig_map.h"

namespace mixer {

namespace {

const char *TAG = "mixer";

constexpr uint32_t kRate = 48000;
// The core runs a 100 Hz tick, so the loop works in 10 ms blocks.
constexpr size_t kFrames = kRate / 100;
constexpr size_t kSamples = kFrames * 2;  // stereo
constexpr int kRangeDb = 96;              // the host links' volume range

i2s_chan_handle_t mac_rx = nullptr;  // I2S0 RX
i2s_chan_handle_t dac_tx = nullptr;  // I2S0 TX
i2s_chan_handle_t pc_rx = nullptr;   // I2S1 RX (slave)

struct Input {
    const char *name;
    std::atomic<int32_t> gain_q16{65536};
    uint32_t frames = 0, timeouts = 0;
    int32_t peak = 0;
};
Input inputs[2];  // kvm_level_host order: PC, Mac

void track_peak(int32_t &peak, const int32_t *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const int32_t v = s[i] >> 8;  // 24-bit audio sits in the top of the slot
        const int32_t a = v < 0 ? -v : v;
        if (a > peak) peak = a;
    }
}

// Reads one block from an input; any part that didn't arrive is silence.
void read_input(i2s_chan_handle_t rx, int32_t *buf, Input &in) {
    size_t got = 0;
    i2s_channel_read(rx, buf, kSamples * sizeof(int32_t), &got, 3);
    if (got < kSamples * sizeof(int32_t)) {
        in.timeouts++;
        memset(reinterpret_cast<uint8_t *>(buf) + got, 0, kSamples * sizeof(int32_t) - got);
    }
    in.frames += got / (2 * sizeof(int32_t));
    track_peak(in.peak, buf, kSamples);
}

int dbfs(int32_t peak) { return peak > 0 ? static_cast<int>(lroundf(20.0f * log10f(peak / 8388607.0f))) : -999; }

void task(void *) {
    static int32_t pc[kSamples], mac[kSamples], out[kSamples];
    int32_t out_peak = 0;
    for (int block = 1;; block++) {
        read_input(mac_rx, mac, inputs[1]);  // paced by our own clock
        read_input(pc_rx, pc, inputs[0]);
        const int64_t gp = inputs[0].gain_q16.load(std::memory_order_relaxed);
        const int64_t gm = inputs[1].gain_q16.load(std::memory_order_relaxed);
        for (size_t i = 0; i < kSamples; i++) {
            int64_t v = ((static_cast<int64_t>(pc[i]) * gp) >> 16) + ((static_cast<int64_t>(mac[i]) * gm) >> 16);
            if (v > INT32_MAX) v = INT32_MAX;
            if (v < INT32_MIN) v = INT32_MIN;
            out[i] = static_cast<int32_t>(v);
        }
        track_peak(out_peak, out, kSamples);
        size_t written = 0;
        i2s_channel_write(dac_tx, out, sizeof out, &written, 3);

        // Every 5 s while either host sends sound: frames per second, gaps and peaks.
        if (block % 500 == 0) {
            if (inputs[0].peak || inputs[1].peak) {
                ESP_LOGI(TAG, "Mac %u/s gaps %u pk %d dB | PC %u/s gaps %u pk %d dB | out pk %d dB",
                         (unsigned)inputs[1].frames / 5, (unsigned)inputs[1].timeouts, dbfs(inputs[1].peak),
                         (unsigned)inputs[0].frames / 5, (unsigned)inputs[0].timeouts, dbfs(inputs[0].peak),
                         dbfs(out_peak));
            }
            for (Input &in : inputs) in.frames = in.timeouts = in.peak = 0;
            out_peak = 0;
        }
    }
}

i2s_std_config_t std_config() {
    i2s_std_config_t cfg = {};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kRate);
    cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.ws = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
    return cfg;
}

}  // namespace

esp_err_t start() {
    inputs[0].name = "PC";
    inputs[1].name = "Mac";
    const gpio_num_t bclk = board::kI2sBclk;
    const gpio_num_t ws = board::kI2sWs;

    // I2S1, slave: the PC link's data, clocked by the pins I2S0 drives.
    i2s_chan_config_t c1 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_SLAVE);
    c1.dma_desc_num = 6;
    c1.dma_frame_num = 240;  // 5 ms per descriptor
    ESP_RETURN_ON_ERROR(i2s_new_channel(&c1, nullptr, &pc_rx), TAG, "I2S1");
    i2s_std_config_t s1 = std_config();
    s1.gpio_cfg.bclk = bclk;
    s1.gpio_cfg.ws = ws;
    s1.gpio_cfg.din = board::kI2sPcIn;
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(pc_rx, &s1), TAG, "I2S1 init");

    // I2S0, master: drives the clocks, reads the Mac link and writes the mix.
    i2s_chan_config_t c0 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    c0.dma_desc_num = 6;
    c0.dma_frame_num = 240;
    c0.auto_clear = true;  // silence, not a repeat, if the loop ever falls behind
    ESP_RETURN_ON_ERROR(i2s_new_channel(&c0, &dac_tx, &mac_rx), TAG, "I2S0");
    i2s_std_config_t s0 = std_config();
    s0.gpio_cfg.bclk = bclk;
    s0.gpio_cfg.ws = ws;
    s0.gpio_cfg.dout = board::kI2sOut;
    s0.gpio_cfg.din = board::kI2sMacIn;
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(dac_tx, &s0), TAG, "I2S0 TX init");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(mac_rx, &s0), TAG, "I2S0 RX init");

    // BCLK and WS are now I2S0's outputs. Feed them back in to I2S1 through the GPIO
    // matrix as well, so it is clocked by exactly the same edges.
    gpio_input_enable(bclk);
    gpio_input_enable(ws);
    esp_rom_gpio_connect_in_signal(bclk, I2S1I_BCK_IN_IDX, false);
    esp_rom_gpio_connect_in_signal(ws, I2S1I_WS_IN_IDX, false);

    // Unconnected data inputs read as silence, not noise.
    gpio_pulldown_en(board::kI2sMacIn);
    gpio_pulldown_en(board::kI2sPcIn);

    ESP_RETURN_ON_ERROR(i2s_channel_enable(pc_rx), TAG, "I2S1 enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(dac_tx), TAG, "I2S0 TX enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(mac_rx), TAG, "I2S0 RX enable");

    if (xTaskCreatePinnedToCore(task, "mixer", 6144, nullptr, 10, nullptr, 1) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "I2S master 48 kHz: BCLK %d WS %d, Mac in %d, PC in %d, mix out %d", bclk, ws, board::kI2sMacIn,
             board::kI2sPcIn, board::kI2sOut);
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
