// deskstrate-bridge: an ESP32-S3 Super Mini on the Mac's dock, and the first "Deskstrate"
// host device (usb_ids.h DS_PID_HOST, docs/usb-hid.md). The Mac sees a USB speaker plus
// HID; the bridge passes the core's kvm_proto between UDP 18200 on Wi-Fi and the Mac's HID
// reports (udp.h, usb.h), and plays the Mac's sound out over I2S (audio.h). The Mac is on a
// work VPN that keeps it from sending to the LAN, so it never needs the network itself.
// Updates itself from GitHub releases like the other boards (ota_pull).
#include "audio.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_test.h"
#include "ota_pull.h"
#include "sdkconfig.h"
#include "status_led.h"
#include "udp.h"
#include "usb.h"
#include "wifi_sta.h"

static const char *TAG = "bridge";
static const char *kHostname = "deskstrate-bridge";

static void fault(const char *what, esp_err_t err) {
    ESP_LOGE(TAG, "%s not started: %s", what, esp_err_to_name(err));
    status_led::set_fault(status_led::kFaultStartup, true);
}

static void on_request(const kvm_msg_t &request) { udp::send_request(request); }

#if CONFIG_DESKSTRATE_BRIDGE_LED_TEST
// A REQUEST for both hubs on guest 2 ("--22"), which no host daemon sends, does what holding
// BOOT does, so the next test can be loaded without overwriting the board's real firmware.
static void on_test_request(const kvm_msg_t &r) {
    if (r.b[KVM_HUB_HID] == KVM_HUB_GUEST2 && r.b[KVM_HUB_MEDIA] == KVM_HUB_GUEST2) led_test::previous_firmware();
}

extern "C" void app_main(void) {
    const esp_err_t usb_err = usb::start(on_test_request);
    ESP_LOGI(TAG, "LED test build %s", esp_app_get_description()->version);
    const esp_err_t err = led_test::start();
    if (err != ESP_OK) ESP_LOGE(TAG, "LED test not started: %s", esp_err_to_name(err));
    // Keep this image only if it can be replaced over USB again; if not, the next reset
    // rolls back to the previous one.
    if (usb_err == ESP_OK && err == ESP_OK) esp_ota_mark_app_valid_cancel_rollback();
}
#else
extern "C" void app_main(void) {
    status_led::start(static_cast<gpio_num_t>(CONFIG_DESKSTRATE_BRIDGE_LED_GPIO));
    // First, so every log line from here on reaches the Mac as a LOG report.
    const esp_err_t usb_err = usb::start(on_request);
    if (usb_err != ESP_OK) fault("USB", usb_err);
    ESP_LOGI(TAG, "Deskstrate bridge %s", esp_app_get_description()->version);

    const esp_err_t audio_err = audio::start();
    if (audio_err != ESP_OK) fault("I2S audio", audio_err);

    esp_err_t err = wifi_sta_start(kHostname);
    if (err != ESP_OK) fault("Wi-Fi", err);
    if (err == ESP_OK) {
        // On USB power: hear the core's broadcasts promptly (wifi_sta.h).
        wifi_sta_no_power_save();
        err = udp::start();
        if (err != ESP_OK) fault("UDP", err);
    }
    if (err == ESP_OK) {
        err = ota_pull::start(ota_pull::kBridgePort);
        if (err != ESP_OK) fault("updater", err);
    }
    // A new OTA image that can't get back on the network, or can't update again, rolls
    // back. USB and audio don't block it: a broken USB side still leaves OTA to fix it.
    ota_pull::confirm_boot(err == ESP_OK);
    status_led::set_ready();

    // While audio flows, a stream summary every 5 s (integers only: a float log from the
    // audio task once stopped every later log): loops, frames in, frames played on I2S,
    // short reads, filling-up loops, peak (24-bit units), dropped vendor reports.
    for (int i = 1;; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        udp::report_level();
        if (i % 50 == 0) {
            const audio::Stats st = audio::stats();
            if (audio_err != ESP_OK || st.frames || st.shorts) {
                ESP_LOGI(TAG, "%sl%u in%u i2s%u sh%u id%u pk%d dr%u", audio_err == ESP_OK ? "" : "NO AUDIO ",
                         (unsigned)st.loops / 5, (unsigned)st.frames / 5, (unsigned)st.played / 5,
                         (unsigned)st.shorts, (unsigned)st.idle, (int)st.peak, (unsigned)usb::dropped());
            }
        }
    }
}
#endif
