#include "update.h"

#include <cstring>

#include "ds_hid.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace update {

namespace {

const char *TAG = "update";

esp_ota_handle_t handle = 0;
const esp_partition_t *target = nullptr;
uint8_t state = 'I';
uint8_t error = DS_UPD_OK;
uint32_t received = 0;
uint32_t size = 0;

void fail(uint8_t why, const char *what, esp_err_t err = ESP_OK) {
    if (handle) esp_ota_abort(handle);
    handle = 0;
    state = 'X';
    error = why;
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s at %u of %u: %s", what, (unsigned)received, (unsigned)size, esp_err_to_name(err));
    } else {
        ESP_LOGE(TAG, "%s at %u of %u", what, (unsigned)received, (unsigned)size);
    }
}

void restart_task(void *) {
    vTaskDelay(pdMS_TO_TICKS(500));  // time for the host to read UPDATE_STATUS and the log to go out
    esp_restart();
}

void begin(uint32_t image_size) {
    if (handle) esp_ota_abort(handle);
    handle = 0;
    received = 0;
    size = image_size;
    error = DS_UPD_OK;
    target = esp_ota_get_next_update_partition(nullptr);
    if (!target) return fail(DS_UPD_FLASH, "no update slot");
    if (image_size == 0 || image_size > target->size) return fail(DS_UPD_TOO_BIG, "image doesn't fit");
    // Sequential writes: each sector is erased as the data reaches it, so begin returns
    // at once rather than erasing the whole slot (seconds) inside one USB request.
    const esp_err_t err = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle);
    if (err != ESP_OK) {
        handle = 0;
        return fail(DS_UPD_FLASH, "begin", err);
    }
    state = 'R';
    ESP_LOGI(TAG, "receiving %u bytes into %s", (unsigned)image_size, target->label);
}

void data(uint32_t offset, const uint8_t *chunk, uint16_t len) {
    if (state != 'R' || !handle) {
        if (state != 'X') fail(DS_UPD_NOT_STARTED, "data before begin");
        return;
    }
    if (offset != received || len == 0 || len > DS_UPD_CHUNK || received + len > size) {
        return fail(DS_UPD_SEQUENCE, "chunk out of order");
    }
    const esp_err_t err = esp_ota_write(handle, chunk, len);
    if (err != ESP_OK) return fail(err == ESP_ERR_OTA_VALIDATE_FAILED ? DS_UPD_BAD_IMAGE : DS_UPD_FLASH, "write", err);
    received += len;
}

void end() {
    if (state != 'R' || !handle) {
        if (state != 'X') fail(DS_UPD_NOT_STARTED, "end before begin");
        return;
    }
    if (received != size) return fail(DS_UPD_BAD_IMAGE, "short image");
    esp_err_t err = esp_ota_end(handle);  // checks the image (header, segments, SHA-256)
    handle = 0;
    if (err != ESP_OK) return fail(err == ESP_ERR_OTA_VALIDATE_FAILED ? DS_UPD_BAD_IMAGE : DS_UPD_FLASH, "image check", err);
    esp_app_desc_t desc = {};
    err = esp_ota_get_partition_description(target, &desc);
    if (err != ESP_OK) return fail(DS_UPD_BAD_IMAGE, "no app description", err);
    const char *mine = esp_app_get_description()->project_name;
    if (strncmp(desc.project_name, mine, sizeof desc.project_name) != 0) {
        ESP_LOGE(TAG, "image is %s, not %s", desc.project_name, mine);
        return fail(DS_UPD_WRONG_BOARD, "wrong board");
    }
    err = esp_ota_set_boot_partition(target);
    if (err != ESP_OK) return fail(DS_UPD_FLASH, "set boot", err);
    state = 'K';
    ESP_LOGI(TAG, "%s %s written; restarting into it", desc.project_name, desc.version);
    xTaskCreate(restart_task, "upd_restart", 2048, nullptr, 5, nullptr);
}

}  // namespace

void on_report(const uint8_t *p, size_t len) {
    if (len < 1 || state == 'K') return;  // restarting: ignore anything more
    switch (p[0]) {
        case 'B':
            if (len >= 5) begin(ds_get32(p + 1));
            break;
        case 'D':
            if (len >= DS_UPD_HEADER) {
                const uint16_t n = static_cast<uint16_t>(p[5] | p[6] << 8);
                if (DS_UPD_HEADER + n > len) return fail(DS_UPD_SEQUENCE, "chunk longer than its report");
                data(ds_get32(p + 1), p + DS_UPD_HEADER, n);
            }
            break;
        case 'E':
            end();
            break;
        case 'A':
            if (handle) esp_ota_abort(handle);
            handle = 0;
            state = 'I';
            error = DS_UPD_OK;
            ESP_LOGI(TAG, "aborted at %u of %u", (unsigned)received, (unsigned)size);
            break;
        default:
            fail(DS_UPD_BAD_COMMAND, "unknown command");
            break;
    }
}

void status(uint8_t *out) { ds_upd_status(out, state, error, received, size); }

}  // namespace update
