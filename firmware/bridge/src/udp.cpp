#include "udp.h"

#include <atomic>
#include <cerrno>
#include <cstring>

#include "ds_hid.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "usb.h"

namespace udp {

namespace {

const char *TAG = "udp";
int sock = -1;
std::atomic<int64_t> daemon_level_ms{-1000000};  // when the Mac's daemon last reported its volume

int64_t now_ms() { return esp_timer_get_time() / 1000; }

uint32_t own_ip() {
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info = {};
    if (!netif || esp_netif_get_ip_info(netif, &info) != ESP_OK) return 0;
    return info.ip.addr;
}

void broadcast(const kvm_msg_t &m) {
    if (sock < 0) return;
    kvm_msg_t copy = m;
    uint8_t raw[KVM_MAX_LEN];
    const unsigned len = kvm_encode(&copy, raw);
    if (!len) return;
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(KVM_PORT);
    to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    sendto(sock, raw, len, 0, reinterpret_cast<sockaddr *>(&to), sizeof to);
}

void on_datagram(const uint8_t *buf, int n) {
    kvm_msg_t m;
    if (kvm_decode(buf, n, KVM_STATE, &m)) {
        usb::send_state(m);
    } else if (kvm_decode(buf, n, KVM_VOLUME, &m)) {
        if (m.host != KVM_HOST_MAC) return;
        uint16_t key = 0;
        switch (m.action) {
            case KVM_VOL_UP: key = DS_CC_VOLUME_UP; break;
            case KVM_VOL_DOWN: key = DS_CC_VOLUME_DOWN; break;
            case KVM_VOL_MUTE: key = DS_CC_MUTE; break;
        }
        if (key) {
            ESP_LOGI(TAG, "volume key %c", m.action);
            usb::press_key(key);
        }
    }
}

void task(void *) {
    uint8_t buf[KVM_MAX_LEN + 1];  // one spare byte: a longer datagram is truncated, so dropped
    for (;;) {
        sockaddr_in from = {};
        socklen_t from_len = sizeof from;
        const int n = recvfrom(sock, buf, sizeof buf, 0, reinterpret_cast<sockaddr *>(&from), &from_len);
        if (n <= 0) {
            if (n < 0) vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (from.sin_addr.s_addr == own_ip()) continue;  // our own broadcast
        on_datagram(buf, n);
    }
}

}  // namespace

esp_err_t start() {
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "socket: errno %d", errno);
        return ESP_FAIL;
    }
    const int on = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(KVM_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, reinterpret_cast<sockaddr *>(&addr), sizeof addr) < 0) {
        ESP_LOGE(TAG, "bind %u: errno %d", (unsigned)KVM_PORT, errno);
        close(sock);
        sock = -1;
        return ESP_FAIL;
    }
    if (xTaskCreate(task, "udp_rx", 3072, nullptr, 6, nullptr) != pdPASS) return ESP_ERR_NO_MEM;
    ESP_LOGI(TAG, "kvm_proto on UDP %u <-> the Mac's HID reports", (unsigned)KVM_PORT);
    return ESP_OK;
}

void send_request(const kvm_msg_t &request) {
    if (request.level[KVM_LEVEL_MAC][0] != KVM_UNKNOWN) daemon_level_ms.store(now_ms());
    broadcast(request);
}

void report_level() {
    static uint32_t seen_changes = 0;
    static int64_t sent_ms = 0;
    static uint8_t sent[KVM_LEVEL_LEN] = {KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN};
    const int64_t now = now_ms();
    if (now - daemon_level_ms.load() < static_cast<int64_t>(KVM_LEVEL_EXPIRE_MS)) return;  // the daemon reports
    if (!usb::mounted()) return;  // undocked: the core lets the Mac's level expire
    const usb::Level l = usb::level();
    if (l.level < 0) return;
    uint8_t field[KVM_LEVEL_LEN];
    kvm_level_set(field, l.level, l.muted);
    const bool changed = l.changes != seen_changes && memcmp(field, sent, KVM_LEVEL_LEN) != 0;
    if (!changed && now - sent_ms < static_cast<int64_t>(KVM_LEVEL_REPORT_MS)) return;
    seen_changes = l.changes;
    const uint8_t none[KVM_SLOTS] = {KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN};
    kvm_msg_t m = kvm_msg(KVM_REQUEST, none);
    memcpy(m.level[KVM_LEVEL_MAC], field, KVM_LEVEL_LEN);
    broadcast(m);
    memcpy(sent, field, KVM_LEVEL_LEN);
    sent_ms = now;
}

void bench_line(const char *text, size_t len) {
    if (sock < 0) return;
    sockaddr_in to = {};
    to.sin_family = AF_INET;
    to.sin_port = htons(18299);
    to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    sendto(sock, text, len, 0, reinterpret_cast<sockaddr *>(&to), sizeof to);
}

}  // namespace udp
