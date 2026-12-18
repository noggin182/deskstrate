#include "identity.h"

#include <cstring>

#include "esp_log.h"
#include "kvm_proto.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

namespace identity {

namespace {

const char *TAG = "identity";
uint8_t host_ = KVM_HOST_MAC;
int led_ = 48;

}  // namespace

void load() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    nvs_handle_t h;
    if (err != ESP_OK || nvs_open("hostlink", NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGW(TAG, "NVS unavailable: Mac, LED on GPIO %d", led_);
        return;
    }
    uint8_t stored_host = 0;
    int32_t stored_led = 0;
    if (nvs_get_u8(h, "host", &stored_host) == ESP_OK &&
        (stored_host == KVM_HOST_MAC || stored_host == KVM_HOST_PC)) {
        host_ = stored_host;
    }
    if (nvs_get_i32(h, "led", &stored_led) == ESP_OK) led_ = stored_led;

    // A build with them set overrides (and stores) them.
    const char *cfg_host = CONFIG_DESKSTRATE_HOSTLINK_HOST;
    if (strcmp(cfg_host, "M") == 0 || strcmp(cfg_host, "P") == 0) host_ = static_cast<uint8_t>(cfg_host[0]);
    if (CONFIG_DESKSTRATE_BRIDGE_LED_GPIO >= -1) led_ = CONFIG_DESKSTRATE_BRIDGE_LED_GPIO;
    if (host_ != stored_host) nvs_set_u8(h, "host", host_);
    if (led_ != stored_led) nvs_set_i32(h, "led", led_);
    nvs_commit(h);
    nvs_close(h);
}

uint8_t host() { return host_; }
int level_index() { return host_ == KVM_HOST_PC ? KVM_LEVEL_PC : KVM_LEVEL_MAC; }
const char *name() { return host_ == KVM_HOST_PC ? "PC" : "Mac"; }
int led_gpio() { return led_; }

}  // namespace identity
