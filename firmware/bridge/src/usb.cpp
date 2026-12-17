#include "usb.h"

#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "ds_hid.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tusb.h"
#include "update.h"
#include "usb_desc.h"
#include "usb_ids.h"

namespace usb {

namespace {

const char *TAG = "usb";

RequestHandler request_handler = nullptr;

// ---- host volume (USB audio feature unit, master channel) --------------------------

// The range we offer the host: -64 dB to 0 dB in 1 dB steps, in UAC's 1/256 dB units.
constexpr int16_t kVolMin = -CONFIG_DESKSTRATE_BRIDGE_VOLUME_MIN_DB * 256;  // menuconfig, default -96 dB
constexpr int16_t kVolMax = 0;
constexpr int16_t kVolRes = 256;

std::atomic<int16_t> volume{0};  // 1/256 dB
std::atomic<bool> muted{false};
std::atomic<bool> volume_known{false};
std::atomic<uint32_t> level_changes{0};
std::atomic<uint32_t> gain{65536};
std::atomic<bool> stream_on{false};

void volume_changed() {
    const int16_t v = volume.load();
    gain.store(muted.load() ? 0 : static_cast<uint32_t>(65536.0f * powf(10.0f, (v / 256.0f) / 20.0f) + 0.5f));
    volume_known.store(true);
    level_changes.fetch_add(1);
}

// ---- outgoing HID reports ---------------------------------------------------------

struct Report {
    uint8_t instance;
    uint8_t id;
    uint8_t len;
    uint8_t data[DS_HID_LOG_LEN];
};

// Two queues: media keys go first and are never dropped behind vendor reports. Windows
// and macOS only read the vendor interface while a program (the daemon) has it open, so
// while nobody does, vendor reports must not hold up the keys.
QueueHandle_t key_queue = nullptr;
QueueHandle_t vendor_queue = nullptr;
SemaphoreHandle_t queued = nullptr;  // counts reports in both queues
uint32_t dropped_reports = 0;        // vendor reports nobody read
// Bench counters for the LOG path: lines seen by log_vprintf, LOG reports queued, refused
// by the queue, and taken by the endpoint (sent).
std::atomic<uint32_t> log_calls{0}, log_queued{0}, log_refused{0}, log_sent{0};
uint8_t last_state[DS_HID_STATE_LEN] = {'-', '-', '-', '-', DS_VOL_UNKNOWN, DS_VOL_UNKNOWN};

bool queue_report(uint8_t instance, uint8_t id, const void *data, size_t len) {
    QueueHandle_t q = instance == HID_INSTANCE_CONSUMER ? key_queue : vendor_queue;
    if (!q || len > DS_HID_LOG_LEN) return false;
    Report r = {};
    r.instance = instance;
    r.id = id;
    r.len = static_cast<uint8_t>(len);
    memcpy(r.data, data, len);
    if (xQueueSend(q, &r, 0) != pdTRUE) return false;
    xSemaphoreGive(queued);
    return true;
}

// Waits up to `ms` for the endpoint, then sends. False if it wasn't taken.
bool send_report(const Report &r, int ms) {
    for (int waited = 0; !tud_hid_n_ready(r.instance); waited++) {
        if (waited >= ms || !tud_mounted()) return false;
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return tud_hid_n_report(r.instance, r.id, r.data, r.len);
}

// Sends the queued reports, keys first. A key report waits for the host (which polls
// every 1-10 ms) for as long as it's attached, so a key-up is never lost. A vendor
// report waits up to 20 ms and is then dropped, so while nobody reads them the queue
// still moves and the keys never wait behind it.
void sender(void *) {
    Report r;
    for (;;) {
        xSemaphoreTake(queued, portMAX_DELAY);
        if (xQueueReceive(key_queue, &r, 0) == pdTRUE) {
            // Never lose a key report while attached: a lost key-up leaves the key held,
            // and the host repeats it (volume slides to 0).
            while (tud_mounted() && !send_report(r, 1000)) {
            }
        } else if (xQueueReceive(vendor_queue, &r, 0) == pdTRUE) {
            if (!tud_mounted()) continue;
            if (!send_report(r, 20)) {
                dropped_reports++;
            } else if (r.id == DS_RID_LOG) {
                log_sent++;
            }
        }
    }
}

// ---- logs: every ESP_LOG line also goes to the Mac as a LOG report -----------------

vprintf_like_t uart_vprintf = nullptr;
char log_line[DS_HID_LOG_LEN + 1];
size_t log_len = 0;
portMUX_TYPE log_mux = portMUX_INITIALIZER_UNLOCKED;

int log_vprintf(const char *fmt, va_list ap) {
    log_calls++;
    va_list copy;
    va_copy(copy, ap);
    const int n = uart_vprintf ? uart_vprintf(fmt, ap) : 0;
    char buf[192];
    const int m = vsnprintf(buf, sizeof buf, fmt, copy);
    va_end(copy);
    if (m <= 0) return n;
    const size_t len = m < static_cast<int>(sizeof buf) ? m : sizeof buf - 1;
    // Never block in a log call; a log from inside the sender just queues.
    if (xPortInIsrContext()) return n;
    taskENTER_CRITICAL(&log_mux);
    // Copy out under the lock, send outside it (a queue send can't run in a critical section).
    // Always the full 63 bytes, zero-padded: Windows drops a shorter report, so every
    // line under 63 characters (and the tail of every longer one) went missing there.
    char lines[4][DS_HID_LOG_LEN] = {};
    size_t lens[4];
    int count = 0;
    for (size_t i = 0; i < len; i++) {
        const char c = buf[i];
        if (c == '\n' || c == '\r' || log_len == DS_HID_LOG_LEN) {
            if (log_len && count < 4) {
                memcpy(lines[count], log_line, log_len);
                lens[count++] = log_len;
            }
            log_len = 0;
            if (c == '\n' || c == '\r') continue;
        }
        log_line[log_len++] = c;
    }
    taskEXIT_CRITICAL(&log_mux);
    for (int i = 0; i < count; i++) {
        if (queue_report(HID_INSTANCE_VENDOR, DS_RID_LOG, lines[i], DS_HID_LOG_LEN)) {
            log_queued++;
        } else {
            log_refused++;
        }
    }
    return n;
}

// ---- strings ------------------------------------------------------------------------

char serial_str[18];  // "D4:05:92:4B:67:D0"
const char lang[] = {0x09, 0x04};
const char *strings[STR_COUNT] = {
    lang,             // STR_LANG: English (0x0409)
    DS_USB_MANUFACTURER,
    "Deskstrate",     // STR_PRODUCT
    serial_str,       // STR_SERIAL
    "Deskstrate",     // STR_AUDIO
};

}  // namespace

esp_err_t start(RequestHandler on_request) {
    request_handler = on_request;
    key_queue = xQueueCreate(8, sizeof(Report));
    vendor_queue = xQueueCreate(32, sizeof(Report));
    queued = xSemaphoreCreateCounting(40, 0);
    if (!key_queue || !vendor_queue || !queued) return ESP_ERR_NO_MEM;
    uart_vprintf = esp_log_set_vprintf(log_vprintf);
    if (xTaskCreate(sender, "usb_tx", 3072, nullptr, 5, nullptr) != pdPASS) return ESP_ERR_NO_MEM;

    uint8_t mac[6] = {};
    esp_efuse_mac_get_default(mac);
    snprintf(serial_str, sizeof serial_str, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);

    tinyusb_config_t cfg = TINYUSB_DEFAULT_CONFIG();
    cfg.descriptor.device = &bridge_desc_device;
    cfg.descriptor.string = strings;
    cfg.descriptor.string_count = STR_COUNT;
    cfg.descriptor.full_speed_config = bridge_desc_config;
    const esp_err_t err = tinyusb_driver_install(&cfg);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "USB: %04x:%04x \"Deskstrate\", serial %s", (unsigned)DS_USB_VID, (unsigned)DS_PID_HOST, serial_str);
    }
    return err;
}

void send_state(const kvm_msg_t &state) {
    uint8_t p[DS_HID_STATE_LEN];
    ds_hid_from_msg(&state, p);
    memcpy(last_state, p, sizeof p);
    queue_report(HID_INSTANCE_VENDOR, DS_RID_STATE, p, sizeof p);
}

void press_key(uint16_t usage) {
    const uint8_t down[DS_HID_CONSUMER_LEN] = {static_cast<uint8_t>(usage & 0xFF), static_cast<uint8_t>(usage >> 8)};
    const uint8_t up[DS_HID_CONSUMER_LEN] = {0, 0};
    queue_report(HID_INSTANCE_CONSUMER, DS_RID_CONSUMER, down, sizeof down);
    queue_report(HID_INSTANCE_CONSUMER, DS_RID_CONSUMER, up, sizeof up);
}

bool mounted() { return tud_mounted(); }

uint32_t dropped() { return dropped_reports; }

LogStats log_stats() { return {log_calls.load(), log_queued.load(), log_refused.load(), log_sent.load()}; }

Level level() {
    Level l;
    l.changes = level_changes.load();
    l.muted = muted.load();
    if (!volume_known.load()) {
        l.level = -1;
    } else {
        const int v = volume.load();
        l.level = ((v - kVolMin) * 100 + (kVolMax - kVolMin) / 2) / (kVolMax - kVolMin);
    }
    return l;
}

uint32_t gain_q16() { return gain.load(); }

bool streaming() { return stream_on.load(); }

}  // namespace usb

// ==== TinyUSB callbacks ===============================================================

using namespace usb;

extern "C" {

// ---- HID ----

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    return instance == HID_INSTANCE_CONSUMER ? bridge_desc_hid_consumer : bridge_desc_hid_vendor;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t type, uint8_t *buffer,
                               uint16_t reqlen) {
    if (instance != HID_INSTANCE_VENDOR) return 0;
    if (report_id == DS_RID_IDENTIFY && type == HID_REPORT_TYPE_FEATURE && reqlen >= DS_HID_IDENTIFY_LEN) {
        ds_hid_identify(DS_BCD_HW_BRIDGE, esp_app_get_description()->version, buffer);
        return DS_HID_IDENTIFY_LEN;
    }
    if (report_id == DS_RID_UPDATE_STATUS && type == HID_REPORT_TYPE_FEATURE && reqlen >= DS_HID_UPDATE_STATUS_LEN) {
        update::status(buffer);
        return DS_HID_UPDATE_STATUS_LEN;
    }
    if (report_id == DS_RID_STATE && type == HID_REPORT_TYPE_INPUT && reqlen >= DS_HID_STATE_LEN) {
        memcpy(buffer, last_state, DS_HID_STATE_LEN);
        return DS_HID_STATE_LEN;
    }
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t type, uint8_t const *buffer,
                           uint16_t bufsize) {
    if (instance != HID_INSTANCE_VENDOR || type != HID_REPORT_TYPE_OUTPUT) return;
    if (report_id == DS_RID_UPDATE) {
        update::on_report(buffer, bufsize);
        return;
    }
    if (report_id != DS_RID_REQUEST) return;
    kvm_msg_t req;
    if (!ds_hid_to_msg(buffer, bufsize, KVM_REQUEST, &req)) {
        ESP_LOGW(TAG, "bad REQUEST report (%u bytes)", (unsigned)bufsize);
        return;
    }
    if (request_handler) request_handler(req);
}

// ---- USB audio (UAC1) ----

// Interface alternate setting: 1 = the host started streaming.
bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
    (void)rhport;
    const uint8_t itf = tu_u16_low(p_request->wIndex);
    const uint8_t alt = tu_u16_low(p_request->wValue);
    if (itf == ITF_AUDIO_STREAMING) {
        stream_on.store(alt != 0);
        ESP_LOGI(TAG, "audio %s", alt ? "streaming" : "stopped");
    }
    return true;
}

bool tud_audio_set_itf_close_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
    (void)rhport;
    if (tu_u16_low(p_request->wIndex) == ITF_AUDIO_STREAMING && tu_u16_low(p_request->wValue) == 0) {
        stream_on.store(false);
    }
    return true;
}

// Endpoint: sampling frequency. Only 48 kHz is offered, so a SET is accepted and a GET
// always answers 48 kHz.
bool tud_audio_set_req_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buf) {
    (void)rhport;
    if (TU_U16_HIGH(p_request->wValue) == AUDIO10_EP_CTRL_SAMPLING_FREQ &&
        p_request->bRequest == AUDIO10_CS_REQ_SET_CUR && p_request->wLength == 3) {
        const uint32_t rate = tu_unaligned_read32(buf) & 0x00FFFFFF;
        if (rate != BRIDGE_SAMPLE_RATE) ESP_LOGW(TAG, "host asked for %u Hz; only %u offered", (unsigned)rate, BRIDGE_SAMPLE_RATE);
        return true;
    }
    return false;
}

bool tud_audio_get_req_ep_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
    if (TU_U16_HIGH(p_request->wValue) == AUDIO10_EP_CTRL_SAMPLING_FREQ &&
        p_request->bRequest == AUDIO10_CS_REQ_GET_CUR) {
        uint8_t freq[3] = {BRIDGE_SAMPLE_RATE & 0xFF, (BRIDGE_SAMPLE_RATE >> 8) & 0xFF, (BRIDGE_SAMPLE_RATE >> 16) & 0xFF};
        return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, freq, sizeof freq);
    }
    return false;
}

// Feature unit: the host's volume and mute. Every channel is treated as the master.
bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buf) {
    (void)rhport;
    if (TU_U16_HIGH(p_request->wIndex) != UAC_FEATURE_UNIT || p_request->bRequest != AUDIO10_CS_REQ_SET_CUR) return false;
    switch (TU_U16_HIGH(p_request->wValue)) {
        case AUDIO10_FU_CTRL_MUTE:
            TU_VERIFY(p_request->wLength == 1);
            muted.store(buf[0] != 0);
            volume_changed();
            return true;
        case AUDIO10_FU_CTRL_VOLUME: {
            TU_VERIFY(p_request->wLength == 2);
            int16_t v = static_cast<int16_t>(tu_unaligned_read16(buf));
            if (v == static_cast<int16_t>(0x8000)) v = kVolMin;  // "silence"
            if (v < kVolMin) v = kVolMin;
            if (v > kVolMax) v = kVolMax;
            volume.store(v);
            volume_changed();
            return true;
        }
    }
    return false;
}

bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
    if (TU_U16_HIGH(p_request->wIndex) != UAC_FEATURE_UNIT) return false;
    switch (TU_U16_HIGH(p_request->wValue)) {
        case AUDIO10_FU_CTRL_MUTE: {
            uint8_t m = muted.load() ? 1 : 0;
            return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, &m, 1);
        }
        case AUDIO10_FU_CTRL_VOLUME: {
            int16_t v;
            switch (p_request->bRequest) {
                case AUDIO10_CS_REQ_GET_CUR: v = volume.load(); break;
                case AUDIO10_CS_REQ_GET_MIN: v = kVolMin; break;
                case AUDIO10_CS_REQ_GET_MAX: v = kVolMax; break;
                case AUDIO10_CS_REQ_GET_RES: v = kVolRes; break;
                default: return false;
            }
            return tud_audio_buffer_and_schedule_control_xfer(rhport, p_request, &v, sizeof v);
        }
    }
    return false;
}

// Feedback by FIFO level: audio.cpp drains the FIFO at the I2S clock's rate, and the host
// is told to speed up or slow down to keep it half full.
void tud_audio_feedback_params_cb(uint8_t func_id, uint8_t alt_itf, audio_feedback_params_t *feedback_param) {
    (void)func_id;
    (void)alt_itf;
    feedback_param->method = AUDIO_FEEDBACK_METHOD_FIFO_COUNT;
    feedback_param->sample_freq = BRIDGE_SAMPLE_RATE;
}

}  // extern "C"
