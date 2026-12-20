// USB descriptors for the sub's speaker board (firmware/sub).
// Audio part follows TinyUSB's uac2_speaker_fb example (MIT, Jerzy Kasenberg / TinyUSB).

#include <string.h>

#include "pico/unique_id.h"
#include "quirk_os_guessing.h"
#include "tusb.h"
#include "usb_descriptors.h"
#include "usb_ids.h"

#define SUB_HID_PROTOCOL_VERSION 0x01

//--------------------------------------------------------------------+
// Device
//--------------------------------------------------------------------+
static tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0201,  // 2.01: has a BOS descriptor (the OS-guessing quirk reads it)
    .bDeviceClass = TUSB_CLASS_MISC,  // IAD
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = DS_USB_VID,
    .idProduct = DS_PID_SPEAKERS,
    .bcdDevice = DS_BCD(DS_BCD_HW_SUB_RP2350, SUB_HID_PROTOCOL_VERSION),
    .iManufacturer = 0x01,
    .iProduct = 0x02,
    .iSerialNumber = 0x03,
    .bNumConfigurations = 0x01,
};

uint8_t const *tud_descriptor_device_cb(void) {
  quirk_os_guessing_desc_device_cb();
  return (uint8_t const *)&desc_device;
}

//--------------------------------------------------------------------+
// HID report descriptor: vendor page, report 1 = status (input)
//--------------------------------------------------------------------+
static uint8_t const desc_hid_report[] = {
    HID_USAGE_PAGE_N(HID_USAGE_PAGE_VENDOR, 2),
    HID_USAGE(0x01),
    HID_COLLECTION(HID_COLLECTION_APPLICATION),
      HID_REPORT_ID(SUB_HID_REPORT_STATUS)
      HID_USAGE(0x02),
      HID_LOGICAL_MIN(0x00),
      HID_LOGICAL_MAX_N(0xff, 2),
      HID_REPORT_SIZE(8),
      HID_REPORT_COUNT(sizeof(sub_status_report_t)),
      HID_INPUT(HID_DATA | HID_VARIABLE | HID_ABSOLUTE),
    HID_COLLECTION_END,
};

uint8_t const *tud_hid_descriptor_report_cb(uint8_t itf) {
  (void)itf;
  return desc_hid_report;
}

//--------------------------------------------------------------------+
// Configuration
//--------------------------------------------------------------------+
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + SUB_AUDIO_DESC_LEN + TUD_HID_DESC_LEN)

#define EPNUM_AUDIO_OUT 0x01
#define EPNUM_AUDIO_FB  0x81
#define EPNUM_HID       0x82

#define STRID_AUDIO 4

// UAC2 speaker, stereo, one alt setting, async iso OUT + feedback IN.
#define SUB_AUDIO_DESCRIPTOR(_fbsize) \
  TUD_AUDIO_DESC_IAD(ITF_NUM_AUDIO_CONTROL, 0x02, 0x00), \
  TUD_AUDIO_DESC_STD_AC(ITF_NUM_AUDIO_CONTROL, 0x00, STRID_AUDIO), \
  TUD_AUDIO_DESC_CS_AC(0x0200, AUDIO_FUNC_DESKTOP_SPEAKER, \
      TUD_AUDIO_DESC_CLK_SRC_LEN + TUD_AUDIO_DESC_INPUT_TERM_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN + \
      TUD_AUDIO_DESC_FEATURE_UNIT_TWO_CHANNEL_LEN, AUDIO_CS_AS_INTERFACE_CTRL_LATENCY_POS), \
  /* Programmable/RW as in TinyUSB's example: Windows sets the rate even when only */ \
  /* one is offered, and a stalled request can stop the stream starting. */ \
  TUD_AUDIO_DESC_CLK_SRC(UAC2_ENTITY_CLOCK, AUDIO_CLOCK_SOURCE_ATT_INT_PRO_CLK, \
      (AUDIO_CTRL_RW << AUDIO_CLOCK_SOURCE_CTRL_CLK_FRQ_POS), UAC2_ENTITY_INPUT_TERMINAL, 0x00), \
  TUD_AUDIO_DESC_INPUT_TERM(UAC2_ENTITY_INPUT_TERMINAL, AUDIO_TERM_TYPE_USB_STREAMING, 0x00, \
      UAC2_ENTITY_CLOCK, 0x02, AUDIO_CHANNEL_CONFIG_FRONT_LEFT | AUDIO_CHANNEL_CONFIG_FRONT_RIGHT, \
      0x00, 0x0000, 0x00), \
  TUD_AUDIO_DESC_OUTPUT_TERM(UAC2_ENTITY_OUTPUT_TERMINAL, AUDIO_TERM_TYPE_OUT_DESKTOP_SPEAKER, \
      UAC2_ENTITY_INPUT_TERMINAL, UAC2_ENTITY_FEATURE_UNIT, UAC2_ENTITY_CLOCK, 0x0000, 0x00), \
  TUD_AUDIO_DESC_FEATURE_UNIT_TWO_CHANNEL(UAC2_ENTITY_FEATURE_UNIT, UAC2_ENTITY_INPUT_TERMINAL, \
      AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_MUTE_POS | AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_VOLUME_POS, \
      0, 0, 0x00), \
  TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING, 0x00, 0x00, 0x00), \
  TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING, 0x01, 0x02, 0x00), \
  TUD_AUDIO_DESC_CS_AS_INT(UAC2_ENTITY_INPUT_TERMINAL, AUDIO_CTRL_NONE, AUDIO_FORMAT_TYPE_I, \
      AUDIO_DATA_FORMAT_TYPE_I_PCM, 0x02, \
      AUDIO_CHANNEL_CONFIG_FRONT_LEFT | AUDIO_CHANNEL_CONFIG_FRONT_RIGHT, 0x00), \
  TUD_AUDIO_DESC_TYPE_I_FORMAT(CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX, CFG_TUD_AUDIO_FUNC_1_RESOLUTION_RX), \
  TUD_AUDIO_DESC_STD_AS_ISO_EP(EPNUM_AUDIO_OUT, \
      (uint8_t)(TUSB_XFER_ISOCHRONOUS | TUSB_ISO_EP_ATT_ASYNCHRONOUS | TUSB_ISO_EP_ATT_DATA), \
      CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX, 0x01), \
  TUD_AUDIO_DESC_CS_AS_ISO_EP(AUDIO_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO_CTRL_NONE, \
      AUDIO_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_MILLISEC, 0x0001), \
  TUD_AUDIO_DESC_STD_AS_ISO_FB_EP(EPNUM_AUDIO_FB, _fbsize, 1)

#define SUB_HID_DESCRIPTOR \
  TUD_HID_DESCRIPTOR(ITF_NUM_HID, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report), EPNUM_HID, \
                     CFG_TUD_HID_EP_BUFSIZE, 10)

static uint8_t const desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    SUB_AUDIO_DESCRIPTOR(4),
    SUB_HID_DESCRIPTOR,
};

// macOS needs a 3-byte feedback endpoint at full speed.
static uint8_t const desc_configuration_osx[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    SUB_AUDIO_DESCRIPTOR(3),
    SUB_HID_DESCRIPTOR,
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  quirk_os_guessing_desc_configuration_cb();
  if (quirk_os_guessing_get() == QUIRK_OS_GUESSING_OSX) return desc_configuration_osx;
  return desc_configuration;
}

//--------------------------------------------------------------------+
// BOS (USB 2.0 extension only; the OS-guessing quirk watches for it)
//--------------------------------------------------------------------+
#define TUD_BOS_USB20_EXT_DESC_LEN 7
#define BOS_TOTAL_LEN (TUD_BOS_DESC_LEN + TUD_BOS_USB20_EXT_DESC_LEN)

static uint8_t const desc_bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    0x07, TUSB_DESC_DEVICE_CAPABILITY, DEVICE_CAPABILITY_USB20_EXTENSION, 0x00, 0x00, 0x00, 0x00,
};

uint8_t const *tud_descriptor_bos_cb(void) {
  quirk_os_guessing_desc_bos_cb();
  return desc_bos;
}

//--------------------------------------------------------------------+
// Strings
//--------------------------------------------------------------------+
static char const *const string_desc_arr[] = {
    NULL,                    // 0: language (handled below)
    DS_USB_MANUFACTURER,     // 1
    "Deskstrate Speakers",   // 2
    NULL,                    // 3: serial = RP2350 unique ID
    "Deskstrate Speakers",   // 4: audio function
};

static uint16_t desc_str[32 + 1];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void)langid;
  quirk_os_guessing_desc_string_cb();
  size_t n;
  if (index == 0) {
    desc_str[1] = 0x0409;
    n = 1;
  } else if (index == 3) {
    char serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(serial, sizeof serial);
    n = strlen(serial);
    for (size_t i = 0; i < n; i++) desc_str[1 + i] = (uint16_t)serial[i];
  } else {
    if (index >= TU_ARRAY_SIZE(string_desc_arr)) return NULL;
    char const *s = string_desc_arr[index];
    n = strlen(s);
    if (n > 32) n = 32;
    for (size_t i = 0; i < n; i++) desc_str[1 + i] = (uint16_t)s[i];
  }
  desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
  return desc_str;
}
