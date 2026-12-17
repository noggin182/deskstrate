// USB descriptors of the bridge: "Deskstrate" (usb_ids.h DS_PID_HOST), a UAC1 speaker
// with feedback plus two HID interfaces (Consumer Control, vendor). Built from TinyUSB's
// tested full-speed speaker example (examples/device/uac2_speaker_fb, MIT, (c) HiFiPhile),
// trimmed to 48 kHz only and a master-channel volume/mute.
//
// Endpoints (the S3 has 6 besides EP0, at most 5 IN including EP0's):
//   0x01 OUT  audio (isochronous)
//   0x81 IN   audio feedback
//   0x82 IN   HID Consumer Control
//   0x83 IN   HID vendor (REQUEST and UPDATE come in by SET_REPORT on EP0)
#include "usb_desc.h"

#include "ds_hid.h"
#include "usb_ids.h"

#define EP_AUDIO       0x01
#define EP_AUDIO_FB    0x81
#define EP_CONSUMER    0x82
#define EP_VENDOR      0x83

#define EP_AUDIO_SIZE  TUD_AUDIO_EP_SIZE(false, BRIDGE_SAMPLE_RATE, BRIDGE_BYTES_PER_SAMPLE, BRIDGE_CHANNELS)

const tusb_desc_device_t bridge_desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    // As in TinyUSB's speaker example (tested on Windows, macOS and Linux).
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = DS_USB_VID,
    .idProduct = DS_PID_HOST,
    .bcdDevice = DS_BCD(DS_BCD_HW_BRIDGE, DS_HID_PROTO),
    .iManufacturer = STR_MANUFACTURER,
    .iProduct = STR_PRODUCT,
    .iSerialNumber = STR_SERIAL,
    .bNumConfigurations = 1,
};

const uint8_t bridge_desc_hid_consumer[] = {
    TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(DS_RID_CONSUMER))
};

const uint8_t bridge_desc_hid_vendor[] = {DS_HID_VENDOR_DESC};

// UAC1 speaker: input terminal (USB) -> feature unit (master mute + volume) -> output
// terminal (speaker), one 48 kHz 16-bit stereo alternate setting, asynchronous with a
// feedback (synch) endpoint.
#define AUDIO_DESC_LEN ( \
    TUD_AUDIO10_DESC_STD_AC_LEN + \
    TUD_AUDIO10_DESC_CS_AC_LEN(1) + \
    TUD_AUDIO10_DESC_INPUT_TERM_LEN + \
    TUD_AUDIO10_DESC_OUTPUT_TERM_LEN + \
    TUD_AUDIO10_DESC_FEATURE_UNIT_LEN(2) + \
    TUD_AUDIO10_DESC_STD_AS_LEN + \
    TUD_AUDIO10_DESC_STD_AS_LEN + \
    TUD_AUDIO10_DESC_CS_AS_INT_LEN + \
    TUD_AUDIO10_DESC_TYPE_I_FORMAT_LEN(1) + \
    TUD_AUDIO10_DESC_STD_AS_ISO_EP_LEN + \
    TUD_AUDIO10_DESC_CS_AS_ISO_EP_LEN + \
    TUD_AUDIO10_DESC_STD_AS_ISO_SYNC_EP_LEN)

#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + AUDIO_DESC_LEN + TUD_HID_DESC_LEN + TUD_HID_DESC_LEN)

const uint8_t bridge_desc_config[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),

    // ---- USB audio (UAC1) ----
    TUD_AUDIO10_DESC_STD_AC(ITF_AUDIO_CONTROL, /*_nEPs*/ 0x00, STR_AUDIO),
    TUD_AUDIO10_DESC_CS_AC(/*_bcdADC*/ 0x0100,
                           /*_totallen*/ (TUD_AUDIO10_DESC_INPUT_TERM_LEN + TUD_AUDIO10_DESC_OUTPUT_TERM_LEN +
                                          TUD_AUDIO10_DESC_FEATURE_UNIT_LEN(2)),
                           /*_itf*/ ITF_AUDIO_STREAMING),
    TUD_AUDIO10_DESC_INPUT_TERM(UAC_INPUT_TERMINAL, AUDIO_TERM_TYPE_USB_STREAMING, /*_assocTerm*/ 0x00,
                                BRIDGE_CHANNELS, AUDIO10_CHANNEL_CONFIG_LEFT_FRONT | AUDIO10_CHANNEL_CONFIG_RIGHT_FRONT,
                                /*_idxchannelnames*/ 0x00, /*_stridx*/ 0x00),
    TUD_AUDIO10_DESC_OUTPUT_TERM(UAC_OUTPUT_TERMINAL, AUDIO_TERM_TYPE_OUT_DESKTOP_SPEAKER, /*_assocTerm*/ 0x00,
                                 /*_srcid*/ UAC_FEATURE_UNIT, /*_stridx*/ 0x00),
    TUD_AUDIO10_DESC_FEATURE_UNIT(UAC_FEATURE_UNIT, /*_srcid*/ UAC_INPUT_TERMINAL, /*_stridx*/ 0x00,
                                  /*_ctrlmaster*/ (AUDIO10_FU_CONTROL_BM_MUTE | AUDIO10_FU_CONTROL_BM_VOLUME),
                                  /*_ctrlch1*/ 0, /*_ctrlch2*/ 0),
    // Alternate 0: no bandwidth.
    TUD_AUDIO10_DESC_STD_AS_INT(ITF_AUDIO_STREAMING, /*_altset*/ 0x00, /*_nEPs*/ 0x00, /*_stridx*/ 0x00),
    // Alternate 1: streaming.
    TUD_AUDIO10_DESC_STD_AS_INT(ITF_AUDIO_STREAMING, /*_altset*/ 0x01, /*_nEPs*/ 0x02, /*_stridx*/ 0x00),
    TUD_AUDIO10_DESC_CS_AS_INT(UAC_INPUT_TERMINAL, /*_delay*/ 0x00, AUDIO10_DATA_FORMAT_TYPE_I_PCM),
    TUD_AUDIO10_DESC_TYPE_I_FORMAT(BRIDGE_CHANNELS, BRIDGE_BYTES_PER_SAMPLE, BRIDGE_BYTES_PER_SAMPLE * 8,
                                   BRIDGE_SAMPLE_RATE),
    TUD_AUDIO10_DESC_STD_AS_ISO_EP(EP_AUDIO, (uint8_t)((uint8_t)TUSB_XFER_ISOCHRONOUS | (uint8_t)TUSB_ISO_EP_ATT_ASYNCHRONOUS),
                                   EP_AUDIO_SIZE, /*_interval*/ 0x01, /*_sync_ep*/ EP_AUDIO_FB),
    TUD_AUDIO10_DESC_CS_AS_ISO_EP(AUDIO10_CS_AS_ISO_DATA_EP_ATT_SAMPLING_FRQ,
                                  AUDIO10_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_UNDEFINED, 0x0000),
    // bRefresh 0, not 1-9 as UAC1 says: the DWC2 controller needs the feedback every 1 ms
    // (= bInterval), and Windows and macOS schedule it by bRefresh. Tested by TinyUSB on
    // Windows, macOS and Linux (see its uac2_speaker_fb example).
    TUD_AUDIO10_DESC_STD_AS_ISO_SYNC_EP(EP_AUDIO_FB, /*_bRefresh*/ 0),

    // ---- HID ----
    // 64-byte interrupt endpoints. (CFG_TUD_HID_EP_BUFSIZE is larger, for the 1031-byte
    // UPDATE reports that come by SET_REPORT on EP0.)
    TUD_HID_DESCRIPTOR(ITF_HID_CONSUMER, 0, HID_ITF_PROTOCOL_NONE, sizeof(bridge_desc_hid_consumer), EP_CONSUMER,
                       64, /*interval ms*/ 10),
    TUD_HID_DESCRIPTOR(ITF_HID_VENDOR, 0, HID_ITF_PROTOCOL_NONE, sizeof(bridge_desc_hid_vendor), EP_VENDOR,
                       64, /*interval ms*/ 1),
};

_Static_assert(sizeof(bridge_desc_config) == CONFIG_LEN, "configuration descriptor length");
