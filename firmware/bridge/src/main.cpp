// A host link: an ESP32-S3 that one host (the Mac or the PC, identity.h) plugs into, the
// prototype of the 426's per-host chip. The host sees "Deskstrate" (usb_ids.h
// DS_PID_HOST, docs/usb-hid.md), a USB speaker plus HID. The link passes kvm_proto between
// the brain and the host's HID reports (kvm_link.h): over the backplane UART when the brain
// polls it (backplane.h), else over UDP 18200 on Wi-Fi (udp.h). It plays the host's sound
// out over I2S to the brain (audio.h). The Mac is on a work VPN that keeps it from sending
// to the LAN, so the host never needs the network itself. Updates itself from GitHub
// releases like the other boards (ota_pull). Until the folder is renamed: firmware/bridge.
#include "audio.h"
#include "esp_app_desc.h"
#include "backplane.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "identity.h"
#include "kvm_link.h"
#include "ota_pull.h"
#include "sdkconfig.h"
#include "status_led.h"
#include "udp.h"
#include "usb.h"
#include "wifi_sta.h"

static const char *TAG = "hostlink";

static void fault(const char *what, esp_err_t err) {
    ESP_LOGE(TAG, "%s not started: %s", what, esp_err_to_name(err));
    status_led::set_fault(status_led::kFaultStartup, true);
}

static void on_request(const kvm_msg_t &request) { kvm_link::send_request(request); }

extern "C" void app_main(void) {
    identity::load();
    status_led::start(static_cast<gpio_num_t>(identity::led_gpio()));
    // First, so every log line from here on reaches the Mac as a LOG report.
    const esp_err_t usb_err = usb::start(on_request);
    if (usb_err != ESP_OK) fault("USB", usb_err);
    ESP_LOGI(TAG, "Deskstrate host link (%s) %s", identity::name(), esp_app_get_description()->version);

    const esp_err_t audio_err = audio::start();
    if (audio_err != ESP_OK) fault("I2S audio", audio_err);

    const esp_err_t bp_err = backplane::start();
    if (bp_err != ESP_OK && bp_err != ESP_ERR_NOT_SUPPORTED) fault("backplane", bp_err);

    // The Mac's link keeps the old bridge's hostname (its DHCP reservation and port forward).
    esp_err_t err = wifi_sta_start(identity::host() == KVM_HOST_PC ? "deskstrate-link-pc" : "deskstrate-bridge");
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
        kvm_link::report_level();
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
