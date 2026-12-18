#include "backplane.h"

#include <atomic>

#include "backplane_proto.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "identity.h"
#include "kvm_link.h"
#include "sdkconfig.h"

namespace backplane {

namespace {

const char *TAG = "backplane";
constexpr uart_port_t kUart = UART_NUM_1;
constexpr int64_t kActiveUs = 2000 * 1000;
QueueHandle_t events = nullptr;
QueueHandle_t outbox = nullptr;
std::atomic<int64_t> heard_us{-kActiveUs};

void reply() {
    uint8_t payload[KVM_MAX_LEN];
    unsigned len = 0;
    kvm_msg_t m;
    if (xQueueReceive(outbox, &m, 0) == pdTRUE) len = kvm_encode(&m, payload);
    uint8_t frame[BP_MAX_FRAME];
    const unsigned n = bp_encode(BP_REPLY(identity::host()), payload, len, frame);
    uart_write_bytes(kUart, frame, n);
}

void task(void *) {
    bp_parser_t parser = {};
    uint8_t buf[128];
    uint32_t reported_bad = 0;
    for (;;) {
        uart_event_t ev;
        if (xQueueReceive(events, &ev, portMAX_DELAY) != pdTRUE) continue;
        if (ev.type == UART_FIFO_OVF || ev.type == UART_BUFFER_FULL) {
            uart_flush_input(kUart);
            xQueueReset(events);
            bp_reset(&parser);
            continue;
        }
        if (ev.type != UART_DATA) continue;
        // Each burst follows an idle gap (the RX timeout): a frame never spans two.
        bp_reset(&parser);
        const int n = uart_read_bytes(kUart, buf, ev.size < sizeof buf ? ev.size : sizeof buf, 0);
        for (int i = 0; i < n; i++) {
            uint8_t addr;
            const uint8_t *payload;
            unsigned len;
            if (!bp_feed(&parser, buf[i], &addr, &payload, &len)) continue;
            if (addr != identity::host() && addr != BP_ADDR_ALL) continue;
            if (addr == identity::host()) {
                reply();  // first: the brain waits only BP_REPLY_MS
                heard_us.store(esp_timer_get_time());
            }
            if (len) kvm_link::on_message(payload, len);
        }
        if (parser.bad != reported_bad) {
            ESP_LOGW(TAG, "%u bad frames", (unsigned)(parser.bad - reported_bad));
            reported_bad = parser.bad;
        }
    }
}

}  // namespace

esp_err_t start() {
    const int rx = CONFIG_DESKSTRATE_HOSTLINK_BACKPLANE_RX_GPIO;
    const int tx = CONFIG_DESKSTRATE_HOSTLINK_BACKPLANE_TX_GPIO;
    if (rx < 0 || tx < 0) return ESP_ERR_NOT_SUPPORTED;
    outbox = xQueueCreate(8, sizeof(kvm_msg_t));
    if (!outbox) return ESP_ERR_NO_MEM;
    uart_config_t cfg = {};
    cfg.baud_rate = static_cast<int>(BP_BAUD);
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    esp_err_t err = uart_driver_install(kUart, 512, 256, 16, &events, 0);
    if (err == ESP_OK) err = uart_param_config(kUart, &cfg);
    if (err == ESP_OK) err = uart_set_pin(kUart, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    // Open-drain: between answers the shared wire belongs to the other links. Its
    // internal pull-up adds to the brain's (no resistor on the wire). The RX pull-up
    // keeps a floating input quiet when the brain isn't wired up.
    if (err == ESP_OK) err = gpio_od_enable(static_cast<gpio_num_t>(tx));
    if (err == ESP_OK) err = gpio_pullup_en(static_cast<gpio_num_t>(tx));
    if (err == ESP_OK) err = gpio_pullup_en(static_cast<gpio_num_t>(rx));
    if (err == ESP_OK) err = uart_set_rx_timeout(kUart, 2);  // 2 symbols idle ends a burst
    if (err != ESP_OK) return err;
    if (xTaskCreate(task, "backplane", 3072, nullptr, 9, nullptr) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "%s link on UART1 RX %d TX %d (open-drain), %u baud", identity::name(), rx, tx, (unsigned)BP_BAUD);
    return ESP_OK;
}

bool active() { return esp_timer_get_time() - heard_us.load() < kActiveUs; }

void send(const kvm_msg_t &m) {
    if (outbox) xQueueSend(outbox, &m, 0);
}

}  // namespace backplane
