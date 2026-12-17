#include "audio.h"

#include <cstring>

#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "tusb.h"
#include "usb.h"
#include "usb_desc.h"

namespace audio {

namespace {

const char *TAG = "audio";

// 1 ms of audio: 48 frames of 16-bit stereo.
constexpr size_t kFrames = BRIDGE_SAMPLE_RATE / 1000;
constexpr size_t kChunk = kFrames * BRIDGE_CHANNELS * BRIDGE_BYTES_PER_SAMPLE;
// Start playing once the USB FIFO is half full, which is where the feedback keeps it.
constexpr uint16_t kPrime = CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ / 2;

i2s_chan_handle_t tx = nullptr;

gpio_num_t pin(int n) { return n < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(n); }

// Moves 1 ms at a time from the USB FIFO to I2S. The I2S write blocks until the DMA has
// room, so the I2S clock paces the loop, and so how fast the FIFO drains; the USB
// feedback then matches the Mac to that clock. Silence fills any gap (not streaming,
// still filling up, or an underrun).
void task(void *) {
    static int16_t buf[kChunk / sizeof(int16_t)];
    bool primed = false;
    bool clock_ok = true;
    uint32_t underruns = 0;
    for (;;) {
        size_t got = 0;
        if (usb::mounted() && usb::streaming()) {
            if (!primed && tud_audio_available() >= kPrime) primed = true;
            if (primed) {
                got = tud_audio_read(buf, kChunk);
                if (got < kChunk && ++underruns % 100 == 1) {
                    ESP_LOGW(TAG, "USB audio ran short (%u so far)", (unsigned)underruns);
                }
                if (got == 0) primed = false;  // the stream stalled: fill up again first
            }
        } else {
            primed = false;
        }
        if (got < kChunk) memset(reinterpret_cast<uint8_t *>(buf) + got, 0, kChunk - got);

        const uint32_t g = usb::gain_q16();
        if (g != 65536) {
            for (size_t i = 0; i < kChunk / sizeof(int16_t); i++) {
                buf[i] = static_cast<int16_t>((static_cast<int32_t>(buf[i]) * static_cast<int32_t>(g)) >> 16);
            }
        }

        size_t written = 0;
        const esp_err_t err = i2s_channel_write(tx, buf, kChunk, &written, pdMS_TO_TICKS(100));
        const bool ok = err == ESP_OK;
        if (ok != clock_ok) {
            clock_ok = ok;
            if (ok) {
                ESP_LOGI(TAG, "I2S clock running");
            } else {
                ESP_LOGW(TAG, "no I2S clock: nothing is playing (is the speaker ESP on?)");
            }
        }
    }
}

}  // namespace

esp_err_t start() {
#if CONFIG_DESKSTRATE_BRIDGE_I2S_MASTER
    const i2s_role_t role = I2S_ROLE_MASTER;
#else
    const i2s_role_t role = I2S_ROLE_SLAVE;
#endif
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, role);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = 96;  // 2 ms per descriptor
    chan_cfg.auto_clear = true;   // silence, not a repeat, if the task ever falls behind
    esp_err_t err = i2s_new_channel(&chan_cfg, &tx, nullptr);
    if (err != ESP_OK) return err;

    i2s_std_config_t std_cfg = {};
    std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BRIDGE_SAMPLE_RATE);
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    std_cfg.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;  // BCLK = 64 x fs
#if CONFIG_DESKSTRATE_BRIDGE_I2S_MASTER
    std_cfg.gpio_cfg.mclk = pin(CONFIG_DESKSTRATE_BRIDGE_I2S_MCLK_GPIO);
#else
    std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
#endif
    std_cfg.gpio_cfg.bclk = pin(CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO);
    std_cfg.gpio_cfg.ws = pin(CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO);
    std_cfg.gpio_cfg.dout = pin(CONFIG_DESKSTRATE_BRIDGE_I2S_DOUT_GPIO);
    std_cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err != ESP_OK) return err;
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) return err;
    if (xTaskCreatePinnedToCore(task, "audio", 4096, nullptr, configMAX_PRIORITIES - 3, nullptr, 1) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2S %s, %u Hz, BCLK %d WS %d DOUT %d", role == I2S_ROLE_MASTER ? "master" : "slave",
             BRIDGE_SAMPLE_RATE, CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO, CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO,
             CONFIG_DESKSTRATE_BRIDGE_I2S_DOUT_GPIO);
    return ESP_OK;
}

}  // namespace audio
