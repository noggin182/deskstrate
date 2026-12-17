// USB descriptors of the bridge (usb_desc.c, C because TinyUSB's descriptor macros are C).
#pragma once

#include <stdint.h>

#include "tusb.h"

#ifdef __cplusplus
extern "C" {
#endif

// Interfaces.
enum {
    ITF_AUDIO_CONTROL = 0,
    ITF_AUDIO_STREAMING,
    ITF_HID_CONSUMER,  // HID instance 0
    ITF_HID_VENDOR,    // HID instance 1
    ITF_TOTAL
};

enum { HID_INSTANCE_CONSUMER = 0, HID_INSTANCE_VENDOR = 1 };

// UAC1 entities in the audio control interface.
enum { UAC_INPUT_TERMINAL = 1, UAC_FEATURE_UNIT = 2, UAC_OUTPUT_TERMINAL = 3 };

// String indices.
enum { STR_LANG = 0, STR_MANUFACTURER, STR_PRODUCT, STR_SERIAL, STR_AUDIO, STR_COUNT };

#define BRIDGE_SAMPLE_RATE      48000
#define BRIDGE_BYTES_PER_SAMPLE 3  // 24-bit PCM, packed
#define BRIDGE_CHANNELS         2

extern const tusb_desc_device_t bridge_desc_device;
extern const uint8_t bridge_desc_config[];
extern const uint8_t bridge_desc_hid_consumer[];
extern const uint8_t bridge_desc_hid_vendor[];

#ifdef __cplusplus
}
#endif
