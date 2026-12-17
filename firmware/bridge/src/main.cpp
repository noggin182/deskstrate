// deskstrate-bridge: an ESP32-S3 Super Mini on the Mac's dock, and the first "Deskstrate"
// host device (usb_ids.h DS_PID_HOST, docs/usb-hid.md). The Mac sees a USB speaker plus
// HID; the bridge passes the core's kvm_proto between UDP 18200 on Wi-Fi and the Mac's HID
// reports (udp.h, usb.h), and plays the Mac's sound out over I2S (audio.h). The Mac is on a
// work VPN that keeps it from sending to the LAN, so it never needs the network itself.
// Updates itself from GitHub releases like the other boards (ota_pull).
#include <cstdio>

#include "audio.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ota_pull.h"
#include "sdkconfig.h"
#include "status_led.h"
#include "tusb.h"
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

    // Bench check, for as long as the stream meter is being debugged: whether audio started,
    // and that its task is running (the boot lines are lost before the host reads them).
    for (int i = 1;; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        udp::report_level();
        if (i % 50 == 0) {  // every 5 s, integers only
            const audio::Stats st = audio::stats();
            char line[96];
            const int n = snprintf(line, sizeof line, "%sl%u in%u i2s%u sh%u id%u pk%d dr%u",
                                   audio_err == ESP_OK ? "" : "NO AUDIO ", (unsigned)st.loops / 5,
                                   (unsigned)st.frames / 5, (unsigned)st.played / 5, (unsigned)st.shorts,
                                   (unsigned)st.idle, (int)st.peak, (unsigned)usb::dropped());
            ESP_LOGI(TAG, "%s", line);
            if (n > 0) udp::bench_line(line, n < (int)sizeof line ? n : sizeof line - 1);
            const usb::LogStats ls = usb::log_stats();
            const int m = snprintf(line, sizeof line, "log calls%u queued%u refused%u sent%u mounted%d stream%d fifo%u",
                                   (unsigned)ls.calls, (unsigned)ls.queued, (unsigned)ls.refused, (unsigned)ls.sent,
                                   (int)usb::mounted(), (int)usb::streaming(), (unsigned)tud_audio_available());
            if (m > 0) udp::bench_line(line, m < (int)sizeof line ? m : sizeof line - 1);
        }
    }
}
