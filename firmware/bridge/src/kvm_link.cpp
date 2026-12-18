#include "kvm_link.h"

#include <atomic>
#include <cstring>

#include "backplane.h"
#include "ds_hid.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "identity.h"
#include "udp.h"
#include "usb.h"

namespace kvm_link {

namespace {

const char *TAG = "link";
std::atomic<int64_t> daemon_level_ms{-1000000};  // when the host's daemon last reported its volume

int64_t now_ms() { return esp_timer_get_time() / 1000; }

void send(const kvm_msg_t &m) {
    if (backplane::active()) {
        backplane::send(m);
    } else {
        udp::broadcast(m);
    }
}

}  // namespace

void on_message(const uint8_t *buf, size_t n) {
    kvm_msg_t m;
    if (kvm_decode(buf, n, KVM_STATE, &m)) {
        usb::send_state(m);
    } else if (kvm_decode(buf, n, KVM_VOLUME, &m)) {
        if (m.host != identity::host()) return;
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

void send_request(const kvm_msg_t &request) {
    if (request.level[identity::level_index()][0] != KVM_UNKNOWN) daemon_level_ms.store(now_ms());
    send(request);
}

void report_level() {
    static uint32_t seen_changes = 0;
    static int64_t sent_ms = 0;
    static uint8_t sent[KVM_LEVEL_LEN] = {KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN};
    const int64_t now = now_ms();
    if (now - daemon_level_ms.load() < static_cast<int64_t>(KVM_LEVEL_EXPIRE_MS)) return;  // the daemon reports
    if (!usb::mounted()) return;  // unplugged: the brain lets the host's level expire
    const usb::Level l = usb::level();
    if (l.level < 0) return;
    uint8_t field[KVM_LEVEL_LEN];
    kvm_level_set(field, l.level, l.muted);
    const bool changed = l.changes != seen_changes && memcmp(field, sent, KVM_LEVEL_LEN) != 0;
    if (!changed && now - sent_ms < static_cast<int64_t>(KVM_LEVEL_REPORT_MS)) return;
    seen_changes = l.changes;
    const uint8_t none[KVM_SLOTS] = {KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN, KVM_UNKNOWN};
    kvm_msg_t m = kvm_msg(KVM_REQUEST, none);
    memcpy(m.level[identity::level_index()], field, KVM_LEVEL_LEN);
    send(m);
    memcpy(sent, field, KVM_LEVEL_LEN);
    sent_ms = now;
}

}  // namespace kvm_link
