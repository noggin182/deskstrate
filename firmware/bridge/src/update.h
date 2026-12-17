// Firmware update over USB HID (ds_hid.h UPDATE / UPDATE_STATUS, docs/usb-hid.md): the
// Mac sends an image (deskstrate-host --update <file.bin>) and the bridge writes it into
// its other OTA slot, checks it, and restarts into it. The new image then has to confirm
// itself like any OTA (ota_pull::confirm_boot), or it rolls back. Updates from GitHub
// releases (ota_pull) carry on as before.
#pragma once

#include <cstddef>
#include <cstdint>

namespace update {

// One UPDATE report's payload. Runs in the USB task: the host's next report waits until
// this returns, which paces the transfer to the flash.
void on_report(const uint8_t *p, size_t len);

// The UPDATE_STATUS payload (ds_hid.h DS_HID_UPDATE_STATUS_LEN bytes).
void status(uint8_t *out);

}  // namespace update
