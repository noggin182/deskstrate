// The Mac's side of the bridge: the S3's USB OTG port running TinyUSB as "Deskstrate",
// the composite USB audio + HID device a host machine sees (usb_ids.h DS_PID_HOST,
// docs/usb-hid.md):
//   - USB audio: a 48 kHz 16-bit stereo speaker with volume and mute (UAC1, as TinyUSB's
//     tested full-speed speaker), played out over I2S by audio.h;
//   - HID Consumer Control: media keys to the Mac (volume up / down / mute);
//   - vendor HID (ds_hid.h): STATE and LOG reports to the Mac, REQUEST reports from it,
//     IDENTIFY on demand.
// The USB serial number is the board's MAC ("D4:05:92:4B:67:D0"), as the old serial bridge's was.
#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "kvm_proto.h"

namespace usb {

// Starts the log hook (every ESP_LOG line also goes to the Mac as a LOG report) and
// TinyUSB. Call first thing in app_main. on_request gets each REQUEST from the Mac (from
// the USB task).
using RequestHandler = void (*)(const kvm_msg_t &request);
esp_err_t start(RequestHandler on_request);

// A STATE report to the Mac. Dropped while the Mac isn't listening.
void send_state(const kvm_msg_t &state);

// Presses and releases a Consumer Control key (ds_hid.h DS_CC_*).
void press_key(uint16_t usage);

// True while a host has the device configured.
bool mounted();

// The host's volume for this device, from USB audio: level 0-100 (-1 until the host
// has set one) and mute. changes() counts every change, so a caller can tell.
struct Level {
    int level;
    bool muted;
    uint32_t changes;
};
Level level();

// The volume as a linear gain for the audio, 0..65536 (65536 = 0 dB); 0 when muted.
uint32_t gain_q16();

// True while the host is streaming audio (the streaming interface's alternate 1).
bool streaming();

// Vendor reports (LOG, STATE) dropped because nobody read them.
uint32_t dropped();

// Bench: the LOG path's counters since boot (see usb.cpp).
struct LogStats { uint32_t calls, queued, refused, sent; };
LogStats log_stats();

}  // namespace usb
