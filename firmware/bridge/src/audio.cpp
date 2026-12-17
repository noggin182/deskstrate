#include "audio.h"

#include <atomic>
#include <cmath>
#include <cstring>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "esp_timer.h"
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
std::atomic<uint32_t> task_loops{0};  // for loops(), read by the main task

gpio_num_t pin(int n) { return n < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(n); }

// Peak level of what the host sends, logged every few seconds while it streams, so the
// USB side can be checked with nothing on the I2S pins.
struct Meter {
    int32_t peak[2] = {0, 0};
    uint32_t frames = 0;  // from USB
    uint32_t played = 0;  // taken by I2S
    uint32_t shorts = 0;  // reads that came up short
    uint32_t loops = 0;
    uint32_t idle = 0;    // loops streaming but not reading (filling up first)
    uint64_t fifo = 0;    // sum of the USB FIFO's fill (bytes) per loop
    int64_t since = 0;

    void add(const int16_t *s, size_t n) {
        for (size_t i = 0; i < n; i++) {
            const int32_t v = s[i] < 0 ? -static_cast<int32_t>(s[i]) : s[i];
            if (v > peak[i & 1]) peak[i & 1] = v;
        }
        frames += n / BRIDGE_CHANNELS;
    }
    static float dbfs(int32_t p) { return p ? 20.0f * log10f(p / 32768.0f) : -99.0f; }
    // Every 5 s while the host is attached, streaming or not (so a silent log means the
    // task is stuck, not just idle).
    void maybe_log(bool streaming) {
        const int64_t now = esp_timer_get_time();
        if (since == 0) since = now;
        if (now - since < 5000000) return;
        const float secs = (now - since) / 1e6f;
        ESP_LOGI(TAG, "%s loops %.0f idle %.0f fifo %u", streaming ? "on" : "off", loops / secs, idle / secs,
                 loops ? (unsigned)(fifo / loops) : 0u);
        // Short enough for one LOG report with the "I (ms) audio: " prefix.
        ESP_LOGI(TAG, "in %.0f i2s %.0f short %u pk %.0f/%.0f g %.0f", frames / secs, played / secs,
                 (unsigned)shorts, dbfs(peak[0]), dbfs(peak[1]), 20.0f * log10f(usb::gain_q16() / 65536.0f + 1e-6f));
        *this = Meter{};
        since = now;
    }
};

// Moves 1 ms at a time from the USB FIFO to I2S. The I2S write blocks until the DMA has
// room, so the I2S clock paces the loop, and so how fast the FIFO drains; the USB
// feedback then matches the host to that clock. Silence fills any gap (not streaming,
// still filling up, or an underrun). With no I2S clock the loop paces itself by the
// timer instead and drops the audio, so the host still sees a working speaker.
void task(void *) {
    static int16_t buf[kChunk / sizeof(int16_t)];
    bool primed = false;
    bool clock_ok = true;
    uint32_t underruns = 0;
    Meter meter;
    int64_t next = esp_timer_get_time();
    for (;;) {
        const bool streaming = usb::mounted() && usb::streaming();
        size_t got = 0;
        meter.loops++;
        task_loops++;
        if (streaming) {
            meter.fifo += tud_audio_available();
            if (!primed && tud_audio_available() >= kPrime) primed = true;
            if (!primed) meter.idle++;
            if (primed) {
                got = tud_audio_read(buf, kChunk);
                if (got < kChunk) meter.shorts++;
                if (got < kChunk && ++underruns % 100 == 1) {
                    ESP_LOGW(TAG, "USB audio ran short (%u so far)", (unsigned)underruns);
                }
                if (got == 0) primed = false;  // the stream stalled: fill up again first
                meter.add(buf, got / sizeof(int16_t));
            }
        } else {
            primed = false;
        }
        meter.maybe_log(streaming);
        if (got < kChunk) memset(reinterpret_cast<uint8_t *>(buf) + got, 0, kChunk - got);

        const uint32_t g = usb::gain_q16();
        if (g != 65536) {
            for (size_t i = 0; i < kChunk / sizeof(int16_t); i++) {
                buf[i] = static_cast<int16_t>((static_cast<int32_t>(buf[i]) * static_cast<int32_t>(g)) >> 16);
            }
        }

        size_t written = 0;
        // With the clock gone, only peek at the DMA (it frees space once the clock is back).
        const esp_err_t err = i2s_channel_write(tx, buf, kChunk, &written, clock_ok ? pdMS_TO_TICKS(100) : 0);
        const bool ok = err == ESP_OK && written == kChunk;
        if (ok) meter.played += kFrames;
        if (ok != clock_ok) {
            clock_ok = ok;
            if (ok) {
                ESP_LOGI(TAG, "I2S clock running");
            } else {
                ESP_LOGW(TAG, "no I2S clock: dropping the audio (is the speaker ESP on?)");
                next = esp_timer_get_time();
            }
        }
        if (!clock_ok) {
            // 1 ms per loop by the timer; sleep a tick whenever more than one is banked.
            next += 1000;
            const int64_t ahead = next - esp_timer_get_time();
            if (ahead > 1000 * portTICK_PERIOD_MS) vTaskDelay(1);
            if (ahead < -100000) next = esp_timer_get_time();  // don't try to catch up after a stall
        }
    }
}

}  // namespace

uint32_t loops() { return task_loops; }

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
#if !CONFIG_DESKSTRATE_BRIDGE_I2S_MASTER
    // Unconnected clock inputs float and pick up noise, which clocks the DMA at some
    // random rate; held low, "no clock" really means no clock.
    if (CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO >= 0) gpio_pulldown_en(pin(CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO));
    if (CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO >= 0) gpio_pulldown_en(pin(CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO));
#endif
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) return err;
    if (xTaskCreatePinnedToCore(task, "audio", 8192, nullptr, configMAX_PRIORITIES - 3, nullptr, 1) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2S %s, %u Hz, BCLK %d WS %d DOUT %d", role == I2S_ROLE_MASTER ? "master" : "slave",
             BRIDGE_SAMPLE_RATE, CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO, CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO,
             CONFIG_DESKSTRATE_BRIDGE_I2S_DOUT_GPIO);
    return ESP_OK;
}

}  // namespace audio
