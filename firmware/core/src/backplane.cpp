#include "backplane.h"

#include "backplane_proto.h"
#include "board_config.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "kvm_server.h"

namespace backplane {

namespace {

const char *TAG = "backplane";
constexpr uart_port_t kUart = UART_NUM_1;
// The core runs a 100 Hz tick, so waits come in 10 ms steps: a link is polled every
// 20 ms or so, and an absent link costs one tick of waiting.
constexpr TickType_t kPollTicks = 1;
constexpr int64_t kOfflineUs = 1000 * 1000;

struct Link {
    uint8_t host;
    const char *name;
    int64_t heard_us;
    bool online;
};
Link links[] = {{KVM_HOST_MAC, "Mac", 0, false}, {KVM_HOST_PC, "PC", 0, false}};

QueueHandle_t outbox = nullptr;  // kvm_msg_t for the links
bp_parser_t parser = {};

void write_frame(uint8_t addr, const kvm_msg_t *m) {
    uint8_t payload[KVM_MAX_LEN];
    const unsigned len = m ? kvm_encode(m, payload) : 0;
    uint8_t frame[BP_MAX_FRAME];
    const unsigned n = bp_encode(addr, payload, len, frame);
    uart_write_bytes(kUart, frame, n);
}

// Polls one link, carrying `m` if set, and hands any REQUEST in its answer to kvm_server.
void poll(Link &l, const kvm_msg_t *m) {
    uart_flush_input(kUart);
    bp_reset(&parser);
    write_frame(l.host, m);
    uart_wait_tx_done(kUart, pdMS_TO_TICKS(2));
    // A link answers within BP_REPLY_MS; the wait for each byte is one tick, the
    // shortest the core's 100 Hz tick allows.
    uint8_t b;
    while (uart_read_bytes(kUart, &b, 1, 1) == 1) {
        uint8_t addr;
        const uint8_t *payload;
        unsigned len;
        if (!bp_feed(&parser, b, &addr, &payload, &len)) continue;
        if (addr != BP_REPLY(l.host)) continue;
        l.heard_us = esp_timer_get_time();
        if (!l.online) ESP_LOGI(TAG, "%s link up", l.name);
        l.online = true;
        kvm_msg_t req;
        if (len && kvm_decode(payload, len, KVM_REQUEST, &req)) kvm_server::submit(req);
        return;
    }
    if (l.online && esp_timer_get_time() - l.heard_us > kOfflineUs) {
        ESP_LOGW(TAG, "%s link down", l.name);
        l.online = false;
    }
}

void task(void *) {
    size_t next = 0;
    uint32_t reported_bad = 0;
    for (;;) {
        // Anything queued goes first: a STATE to everyone (no answer), a VOLUME as its
        // host's poll.
        kvm_msg_t m;
        while (xQueueReceive(outbox, &m, 0) == pdTRUE) {
            if (m.type == KVM_VOLUME) {
                for (Link &l : links) {
                    if (l.host == m.host) poll(l, &m);
                }
            } else {
                write_frame(BP_ADDR_ALL, &m);
                uart_wait_tx_done(kUart, pdMS_TO_TICKS(2));
            }
        }
        poll(links[next], nullptr);
        next = (next + 1) % (sizeof links / sizeof links[0]);
        if (parser.bad != reported_bad) {
            ESP_LOGW(TAG, "%u bad frames", (unsigned)(parser.bad - reported_bad));
            reported_bad = parser.bad;
        }
        vTaskDelay(kPollTicks);
    }
}

}  // namespace

void start() {
    outbox = xQueueCreate(8, sizeof(kvm_msg_t));
    uart_config_t cfg = {};
    cfg.baud_rate = static_cast<int>(BP_BAUD);
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    esp_err_t err = outbox ? ESP_OK : ESP_ERR_NO_MEM;
    if (err == ESP_OK) err = uart_driver_install(kUart, 512, 256, 0, nullptr, 0);
    if (err == ESP_OK) err = uart_param_config(kUart, &cfg);
    if (err == ESP_OK) err = uart_set_pin(kUart, board::kBackplaneTx, board::kBackplaneRx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    // The shared answer line idles high through the 4.7k on the board; the internal
    // pull-up keeps it quiet with no links wired.
    if (err == ESP_OK) err = gpio_pullup_en(board::kBackplaneRx);
    if (err != ESP_OK || xTaskCreate(task, "backplane", 3072, nullptr, 5, nullptr) != pdPASS) {
        ESP_LOGE(TAG, "not started: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "polling host links on UART1 TX %d RX %d, %u baud", board::kBackplaneTx, board::kBackplaneRx,
             (unsigned)BP_BAUD);
}

void send(const kvm_msg_t &m) {
    if (outbox) xQueueSend(outbox, &m, 0);
}

}  // namespace backplane
