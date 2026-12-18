#include "audio.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "soc/gpio_sig_map.h"

namespace audio {

namespace {

const char *TAG = "audio";

constexpr uint32_t kRate = 48000;
constexpr size_t kFrames = kRate / 1000;  // 1 ms
constexpr size_t kSamples = kFrames * 2;  // stereo

i2s_chan_handle_t line_rx = nullptr;  // I2S0 RX: PCM1808
i2s_chan_handle_t dac_tx = nullptr;   // I2S0 TX: the mix
i2s_chan_handle_t mac_rx = nullptr;   // I2S1 RX: the bridge

struct InputCounters {
    std::atomic<uint32_t> frames{0}, timeouts{0};
    std::atomic<int32_t> peak{0};
};
InputCounters mac_c, line_c;
std::atomic<uint32_t> played{0};
std::atomic<int32_t> mix_peak{0};
std::atomic<int32_t> mac_gain_q16{65536};

gpio_num_t pin(int n) { return n < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(n); }

void track_peak(std::atomic<int32_t> &peak, const int32_t *s, size_t n) {
    int32_t p = peak.load(std::memory_order_relaxed);
    for (size_t i = 0; i < n; i++) {
        const int32_t v = s[i] >> 8;  // 24-bit audio sits in the top of the slot
        const int32_t a = v < 0 ? -v : v;
        if (a > p) p = a;
    }
    peak.store(p, std::memory_order_relaxed);
}

// Reads 1 ms from one input; any part that didn't arrive is silence.
void read_input(i2s_chan_handle_t rx, int32_t *buf, InputCounters &c) {
    size_t got = 0;
    i2s_channel_read(rx, buf, kSamples * sizeof(int32_t), &got, pdMS_TO_TICKS(5));
    if (got < kSamples * sizeof(int32_t)) {
        c.timeouts++;
        memset(reinterpret_cast<uint8_t *>(buf) + got, 0, kSamples * sizeof(int32_t) - got);
    }
    c.frames += got / (2 * sizeof(int32_t));
    track_peak(c.peak, buf, kSamples);
}

// 1 ms per loop, paced by our own I2S clock (the line-in read blocks until it's there).
void task(void *) {
    static int32_t line[kSamples], mac[kSamples], out[kSamples];
    for (;;) {
        read_input(line_rx, line, line_c);
        read_input(mac_rx, mac, mac_c);
        const int64_t g = mac_gain_q16.load(std::memory_order_relaxed);
        for (size_t i = 0; i < kSamples; i++) {
            int64_t v = static_cast<int64_t>(line[i]) + ((static_cast<int64_t>(mac[i]) * g) >> 16);
            if (v > INT32_MAX) v = INT32_MAX;
            if (v < INT32_MIN) v = INT32_MIN;
            out[i] = static_cast<int32_t>(v);
        }
        track_peak(mix_peak, out, kSamples);
        size_t written = 0;
        i2s_channel_write(dac_tx, out, sizeof out, &written, pdMS_TO_TICKS(5));
        played += written / (2 * sizeof(int32_t));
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
    const gpio_num_t bclk = pin(CONFIG_SPEAKER_I2S_BCLK_GPIO);
    const gpio_num_t ws = pin(CONFIG_SPEAKER_I2S_WS_GPIO);

    // I2S1, slave: the bridge's data, clocked by the pins I2S0 drives.
    i2s_chan_config_t c1 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_SLAVE);
    c1.dma_desc_num = 4;
    c1.dma_frame_num = 96;  // 2 ms per descriptor
    ESP_RETURN_ON_ERROR(i2s_new_channel(&c1, nullptr, &mac_rx), TAG, "I2S1");
    i2s_std_config_t s1 = std_config();
    s1.gpio_cfg.bclk = bclk;
    s1.gpio_cfg.ws = ws;
    s1.gpio_cfg.din = pin(CONFIG_SPEAKER_MAC_DIN_GPIO);
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(mac_rx, &s1), TAG, "I2S1 init");

    // I2S0, master: drives the clocks; reads the ADC and writes the mix.
    i2s_chan_config_t c0 = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    c0.dma_desc_num = 4;
    c0.dma_frame_num = 96;
    c0.auto_clear = true;  // silence, not a repeat, if the loop ever falls behind
    ESP_RETURN_ON_ERROR(i2s_new_channel(&c0, &dac_tx, &line_rx), TAG, "I2S0");
    i2s_std_config_t s0 = std_config();
    s0.gpio_cfg.mclk = pin(CONFIG_SPEAKER_MCLK_GPIO);
    s0.gpio_cfg.bclk = bclk;
    s0.gpio_cfg.ws = ws;
    s0.gpio_cfg.dout = pin(CONFIG_SPEAKER_DAC_DOUT_GPIO);
    s0.gpio_cfg.din = pin(CONFIG_SPEAKER_ADC_DIN_GPIO);
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(dac_tx, &s0), TAG, "I2S0 TX init");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(line_rx, &s0), TAG, "I2S0 RX init");

    // BCLK and WS are now I2S0's outputs. Feed them back in to I2S1 through the GPIO
    // matrix as well, so it is clocked by exactly the same edges.
    gpio_input_enable(bclk);
    gpio_input_enable(ws);
    esp_rom_gpio_connect_in_signal(bclk, I2S1I_BCK_IN_IDX, false);
    esp_rom_gpio_connect_in_signal(ws, I2S1I_WS_IN_IDX, false);

    // Unconnected data inputs read as silence, not noise.
    gpio_pulldown_en(pin(CONFIG_SPEAKER_MAC_DIN_GPIO));
    gpio_pulldown_en(pin(CONFIG_SPEAKER_ADC_DIN_GPIO));

    ESP_RETURN_ON_ERROR(i2s_channel_enable(mac_rx), TAG, "I2S1 enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(dac_tx), TAG, "I2S0 TX enable");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(line_rx), TAG, "I2S0 RX enable");

    if (xTaskCreatePinnedToCore(task, "audio", 8192, nullptr, 10, nullptr, 1) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2S master 48 kHz: MCLK %d BCLK %d WS %d, Mac in %d, line in %d, DAC out %d",
             CONFIG_SPEAKER_MCLK_GPIO, CONFIG_SPEAKER_I2S_BCLK_GPIO, CONFIG_SPEAKER_I2S_WS_GPIO,
             CONFIG_SPEAKER_MAC_DIN_GPIO, CONFIG_SPEAKER_ADC_DIN_GPIO, CONFIG_SPEAKER_DAC_DOUT_GPIO);
    return ESP_OK;
}

Stats stats() {
    Stats s;
    s.mac = {mac_c.frames.exchange(0), mac_c.timeouts.exchange(0), mac_c.peak.exchange(0)};
    s.line = {line_c.frames.exchange(0), line_c.timeouts.exchange(0), line_c.peak.exchange(0)};
    s.played = played.exchange(0);
    s.peak = mix_peak.exchange(0);
    return s;
}

void set_mac_gain_db(float db) {
    mac_gain_q16.store(static_cast<int32_t>(65536.0f * powf(10.0f, db / 20.0f) + 0.5f));
}

}  // namespace audio
