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

// 1 ms of audio: 48 frames of 24-bit stereo, packed 3 bytes per sample as USB sends it.
constexpr size_t kFrames = BRIDGE_SAMPLE_RATE / 1000;
constexpr size_t kChunk = kFrames * BRIDGE_CHANNELS * BRIDGE_BYTES_PER_SAMPLE;
// Start playing once the USB FIFO is half full, which is where the feedback keeps it.
constexpr uint16_t kPrime = CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ / 2;

i2s_chan_handle_t tx = nullptr;

gpio_num_t pin(int n) { return n < 0 ? I2S_GPIO_UNUSED : static_cast<gpio_num_t>(n); }

// Stream counters for the bench, read by stats(). The audio task never logs from its
// loop itself: one float log there stopped every later log on the bridge.
struct Counters {
    std::atomic<uint32_t> loops{0}, frames{0}, played{0}, shorts{0}, idle{0};
    std::atomic<int32_t> peak{0};
};
Counters counters;

constexpr size_t kSamples = kFrames * BRIDGE_CHANNELS;

// Unpacks 3-byte little-endian samples into 32-bit I2S slots, MSB-aligned (the low byte
// stays 0), and tracks the peak in 24-bit units (full scale 8388607).
void unpack(const uint8_t *in, int32_t *out, size_t n) {
    int32_t p = counters.peak.load(std::memory_order_relaxed);
    for (size_t i = 0; i < n; i++, in += 3) {
        const int32_t v = static_cast<int32_t>((uint32_t(in[0]) << 8) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 24));
        out[i] = v;
        const int32_t a = v < 0 ? -(v >> 8) : (v >> 8);
        if (a > p) p = a;
    }
    counters.peak.store(p, std::memory_order_relaxed);
}

// Moves 1 ms at a time from the USB FIFO to I2S. The I2S write blocks until the DMA has
// room, so the I2S clock paces the loop, and so how fast the FIFO drains; the USB
// feedback then matches the host to that clock. Silence fills any gap (not streaming,
// still filling up, or an underrun). With no I2S clock the loop paces itself by the
// timer instead and drops the audio, so the host still sees a working speaker.
void task(void *) {
    static uint8_t raw[kChunk];
    static int32_t buf[kSamples];
    bool primed = false;
    bool clock_ok = true;
    uint32_t underruns = 0;
    int64_t next = esp_timer_get_time();
    for (;;) {
        const bool streaming = usb::mounted() && usb::streaming();
        size_t got = 0;
        counters.loops++;
        if (streaming) {
            if (!primed && tud_audio_available() >= kPrime) primed = true;
            if (!primed) counters.idle++;
            if (primed) {
                got = tud_audio_read(raw, kChunk);
                if (got < kChunk) counters.shorts++;
                if (got < kChunk && ++underruns % 100 == 1) {
                    ESP_LOGW(TAG, "USB audio ran short (%u so far)", (unsigned)underruns);
                }
                if (got == 0) primed = false;  // the stream stalled: fill up again first
                counters.frames += got / (BRIDGE_CHANNELS * BRIDGE_BYTES_PER_SAMPLE);
            }
        } else {
            primed = false;
        }
        if (got < kChunk) memset(raw + got, 0, kChunk - got);
        // Raw stream out: the host's volume is not applied here (Matt, 17 Dec). It travels
        // separately as dB and is applied downstream.
        unpack(raw, buf, kSamples);

        size_t written = 0;
        // With the clock gone, only peek at the DMA (it frees space once the clock is back).
        const esp_err_t err = i2s_channel_write(tx, buf, sizeof(buf), &written, clock_ok ? pdMS_TO_TICKS(100) : 0);
        const bool ok = err == ESP_OK && written == sizeof(buf);
        if (ok) counters.played += kFrames;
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

Stats stats() {
    Stats st;
    st.loops = counters.loops.exchange(0);
    st.frames = counters.frames.exchange(0);
    st.played = counters.played.exchange(0);
    st.shorts = counters.shorts.exchange(0);
    st.idle = counters.idle.exchange(0);
    st.peak = counters.peak.exchange(0);
    return st;
}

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
    std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    std_cfg.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;  // BCLK = 64 x fs, 24-bit data MSB-first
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
    // Below the TinyUSB task (priority 5, also on core 1): it must run every 1 ms to take
    // each isochronous packet, and a busier audio task above it starved it, losing ~60%
    // of the stream and holding up HID reports. The DMA (8 ms) covers the short waits.
    if (xTaskCreatePinnedToCore(task, "audio", 8192, nullptr, 4, nullptr, 1) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "I2S %s, %u Hz, BCLK %d WS %d DOUT %d", role == I2S_ROLE_MASTER ? "master" : "slave",
             BRIDGE_SAMPLE_RATE, CONFIG_DESKSTRATE_BRIDGE_I2S_BCLK_GPIO, CONFIG_DESKSTRATE_BRIDGE_I2S_WS_GPIO,
             CONFIG_DESKSTRATE_BRIDGE_I2S_DOUT_GPIO);
    return ESP_OK;
}

}  // namespace audio
