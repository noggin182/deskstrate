/*
 * ds_hid.h - the HID reports of the "Deskstrate" host device (usb_ids.h DS_PID_HOST): the
 * composite USB audio + HID device a host machine sees. Today that's the Mac bridge
 * (firmware/bridge); on core rev 2 it's the per-host RP2040. Spec: docs/usb-hid.md.
 * Plain C, so the firmware (ESP-IDF, Pico SDK) and the host daemons share it.
 *
 * "In" and "out" are from the host's side: in = device -> host, out = host -> device.
 *
 * Two HID interfaces, so the host's daemon opens only the vendor one:
 *   Consumer Control (usage page 0x0C), report ID 1, in, 2 bytes: one 16-bit usage
 *     (little-endian), 0 = released. The OS acts on it itself, like a keyboard's media
 *     keys. This is how Deskstrate nudges the host's volume.
 *   Vendor (usage page DS_HID_USAGE_PAGE), report IDs 2-5, DS_HID_VENDOR_DESC below:
 *     2 STATE    in       6 bytes  the core's state, sent on every change
 *     3 REQUEST  out      6 bytes  what the host wants; same layout, '-' = leave alone
 *     4 LOG      in      63 bytes  one log line from the device, text, zero-padded
 *     5 IDENTIFY feature 16 bytes  hardware variant, protocol version, build (read on demand)
 *     6 UPDATE   out   1031 bytes  firmware update: begin / data / end / abort (below)
 *     7 UPDATE_STATUS feature 16   firmware update progress and result
 *   No OUT endpoint: the host sends REQUEST and UPDATE with SET_REPORT on the control
 *   pipe, which also paces an update: the device takes the next report once it has
 *   written the last one.
 *
 * STATE / REQUEST payload (after the report ID):
 *   [0..3] left monitor, right monitor, HID hub, media hub: the kvm_proto.h slot letters
 *          ('P' 'M' 'G' 'X', lower case asleep, '^' '~', '1' '2', '-')
 *   [4]    PC volume   } DS_VOL_UNKNOWN (0xFF), or level 0-100 with DS_VOL_MUTED (0x80)
 *   [5]    Mac volume  } set when muted
 * The host owns its volume: a REQUEST only ever fills in its own volume byte.
 *
 * Firmware update (UPDATE payload, little-endian):
 *   [0]     command: 'B' begin, 'D' data, 'E' end, 'A' abort
 *   [1..4]  'B': the image's size; 'D': this chunk's offset (chunks in order, from 0)
 *   [5..6]  'D': this chunk's length, 1..DS_UPD_CHUNK
 *   [7..]   'D': the chunk
 * 'E' checks the whole image (the device's own image check, and that it is firmware for
 * this device), makes it the boot image and restarts into it. The device's usual rollback
 * still applies to the new image. The host reads UPDATE_STATUS to see how it went:
 *   [0]     state: 'I' idle, 'R' receiving, 'K' done (restarting), 'X' failed
 *   [1]     error (enum ds_upd_error) when 'X'
 *   [2..5]  bytes received
 *   [6..9]  image size
 */
#ifndef DS_HID_H
#define DS_HID_H

#include <stdint.h>
#include <string.h>

#include "kvm_proto.h"

#define DS_HID_PROTO          1u       /* bcdDevice low byte (usb_ids.h DS_BCD) */
#define DS_HID_USAGE_PAGE     0xFF44u  /* vendor-defined ('D'); QMK raw HID is 0xFF60 */
#define DS_HID_USAGE          0x01u

/* Anonymous enums, not macros, so Swift imports them as plain integers. */
enum {
    DS_RID_CONSUMER = 1,
    DS_RID_STATE    = 2,
    DS_RID_REQUEST  = 3,
    DS_RID_LOG      = 4,
    DS_RID_IDENTIFY = 5,
    DS_RID_UPDATE   = 6,
    DS_RID_UPDATE_STATUS = 7,
};

enum {
    DS_HID_CONSUMER_LEN = 2,
    DS_HID_STATE_LEN    = 6,   /* STATE and REQUEST */
    DS_HID_LOG_LEN      = 63,
    DS_HID_IDENTIFY_LEN = 16,
    DS_UPD_CHUNK        = 1024,
    DS_UPD_HEADER       = 7,
    DS_HID_UPDATE_LEN   = DS_UPD_HEADER + DS_UPD_CHUNK,  /* 1031 */
    DS_HID_UPDATE_STATUS_LEN = 16,
    DS_VOL_MUTED        = 0x80,
    DS_VOL_UNKNOWN      = 0xFF,
};

/* Consumer Control usages (HID Usage Tables, page 0x0C). */
enum {
    DS_CC_VOLUME_UP   = 0x00E9,
    DS_CC_VOLUME_DOWN = 0x00EA,
    DS_CC_MUTE        = 0x00E2,
    DS_CC_PLAY_PAUSE  = 0x00CD,
};

enum ds_upd_error {
    DS_UPD_OK          = 0,
    DS_UPD_NOT_STARTED = 1,  /* 'D' or 'E' without a 'B' */
    DS_UPD_SEQUENCE    = 2,  /* a chunk out of order, or past the size */
    DS_UPD_TOO_BIG     = 3,  /* larger than the device's update slot */
    DS_UPD_FLASH       = 4,  /* writing failed */
    DS_UPD_BAD_IMAGE   = 5,  /* the device's image check failed, or it was short */
    DS_UPD_WRONG_BOARD = 6,  /* a valid image, but for another device */
    DS_UPD_BAD_COMMAND = 7,
};

/* IDENTIFY payload: [0] hardware (usb_ids.h DS_BCD_HW_*), [1] DS_HID_PROTO,
 * [2..15] the firmware's build ("build-260.1"), zero-padded, not terminated if 14 long. */

/* Report descriptor of the vendor interface. */
#define DS_HID_VENDOR_DESC \
    0x06, 0x44, 0xFF,       /* Usage Page (Vendor 0xFF44) */ \
    0x09, 0x01,             /* Usage (1) */ \
    0xA1, 0x01,             /* Collection (Application) */ \
    0x15, 0x00,             /*   Logical Minimum (0) */ \
    0x26, 0xFF, 0x00,       /*   Logical Maximum (255) */ \
    0x75, 0x08,             /*   Report Size (8) */ \
    0x85, DS_RID_STATE,     /*   Report ID (2) */ \
    0x09, 0x02,             /*   Usage (2) */ \
    0x95, DS_HID_STATE_LEN, /*   Report Count (6) */ \
    0x81, 0x02,             /*   Input (Data, Var, Abs) */ \
    0x85, DS_RID_REQUEST,   /*   Report ID (3) */ \
    0x09, 0x03,             /*   Usage (3) */ \
    0x95, DS_HID_STATE_LEN, /*   Report Count (6) */ \
    0x91, 0x02,             /*   Output (Data, Var, Abs) */ \
    0x85, DS_RID_LOG,       /*   Report ID (4) */ \
    0x09, 0x04,             /*   Usage (4) */ \
    0x95, DS_HID_LOG_LEN,   /*   Report Count (63) */ \
    0x81, 0x02,             /*   Input (Data, Var, Abs) */ \
    0x85, DS_RID_IDENTIFY,  /*   Report ID (5) */ \
    0x09, 0x05,             /*   Usage (5) */ \
    0x95, DS_HID_IDENTIFY_LEN, /* Report Count (16) */ \
    0xB1, 0x02,             /*   Feature (Data, Var, Abs) */ \
    0x85, DS_RID_UPDATE,    /*   Report ID (6) */ \
    0x09, 0x06,             /*   Usage (6) */ \
    0x96, (DS_HID_UPDATE_LEN & 0xFF), (DS_HID_UPDATE_LEN >> 8), /* Report Count (1031) */ \
    0x91, 0x02,             /*   Output (Data, Var, Abs) */ \
    0x85, DS_RID_UPDATE_STATUS, /* Report ID (7) */ \
    0x09, 0x07,             /*   Usage (7) */ \
    0x95, DS_HID_UPDATE_STATUS_LEN, /* Report Count (16) */ \
    0xB1, 0x02,             /*   Feature (Data, Var, Abs) */ \
    0xC0                    /* End Collection */

/* ---- volume byte <-> kvm_proto volume field ("42%", "42/", "---") ----------------- */

static inline uint8_t ds_vol_from_field(const uint8_t f[KVM_LEVEL_LEN]) {
    const int level = kvm_level_get(f);
    if (level < 0) return DS_VOL_UNKNOWN;
    return (uint8_t)(level | (kvm_level_muted(f) ? DS_VOL_MUTED : 0));
}

/* 0 if the byte is out of range (a level over 100). */
static inline int ds_vol_to_field(uint8_t v, uint8_t f[KVM_LEVEL_LEN]) {
    if (v == DS_VOL_UNKNOWN) {
        kvm_level_set(f, -1, 0);
        return 1;
    }
    const int level = v & ~DS_VOL_MUTED;
    if (level > 100) return 0;
    kvm_level_set(f, level, v & DS_VOL_MUTED);
    return 1;
}

/* ---- STATE / REQUEST payload <-> kvm_msg_t ---------------------------------------- */

/* Payload (no report ID) of a STATE or REQUEST message. */
static inline void ds_hid_from_msg(const kvm_msg_t *m, uint8_t out[DS_HID_STATE_LEN]) {
    memcpy(out, m->b, KVM_SLOTS);
    out[4] = ds_vol_from_field(m->level[KVM_LEVEL_PC]);
    out[5] = ds_vol_from_field(m->level[KVM_LEVEL_MAC]);
}

/* type: KVM_STATE (from a STATE report) or KVM_REQUEST (from a REQUEST report). 1 if the
 * payload is valid for that type, by the same table as kvm_decode(). */
static inline int ds_hid_to_msg(const uint8_t *p, int len, uint8_t type, kvm_msg_t *out) {
    if (len < (int)DS_HID_STATE_LEN) return 0;
    *out = kvm_msg(type, p);
    return kvm_slots_valid(type, out->b) && ds_vol_to_field(p[4], out->level[KVM_LEVEL_PC]) &&
           ds_vol_to_field(p[5], out->level[KVM_LEVEL_MAC]);
}

/* IDENTIFY payload. build: the firmware's version string. */
static inline void ds_hid_identify(uint8_t hw, const char *build, uint8_t out[DS_HID_IDENTIFY_LEN]) {
    memset(out, 0, DS_HID_IDENTIFY_LEN);
    out[0] = hw;
    out[1] = (uint8_t)DS_HID_PROTO;
    const size_t n = build ? strlen(build) : 0;
    memcpy(out + 2, build, n < DS_HID_IDENTIFY_LEN - 2 ? n : DS_HID_IDENTIFY_LEN - 2);
}

/* ---- firmware update ---------------------------------------------------------------- */

static inline void ds_put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static inline uint32_t ds_get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* UPDATE payloads (DS_HID_UPDATE_LEN bytes, zero-filled). */
static inline void ds_upd_begin(uint8_t out[DS_HID_UPDATE_LEN], uint32_t size) {
    memset(out, 0, DS_HID_UPDATE_LEN);
    out[0] = 'B';
    ds_put32(out + 1, size);
}

static inline void ds_upd_data(uint8_t out[DS_HID_UPDATE_LEN], uint32_t offset, const uint8_t *data, uint16_t len) {
    memset(out, 0, DS_HID_UPDATE_LEN);
    if (len > DS_UPD_CHUNK) len = DS_UPD_CHUNK;
    out[0] = 'D';
    ds_put32(out + 1, offset);
    out[5] = (uint8_t)len;
    out[6] = (uint8_t)(len >> 8);
    memcpy(out + DS_UPD_HEADER, data, len);
}

static inline void ds_upd_command(uint8_t out[DS_HID_UPDATE_LEN], uint8_t command) {
    memset(out, 0, DS_HID_UPDATE_LEN);
    out[0] = command;
}

/* UPDATE_STATUS payload. */
static inline void ds_upd_status(uint8_t out[DS_HID_UPDATE_STATUS_LEN], uint8_t state, uint8_t error,
                                 uint32_t received, uint32_t size) {
    memset(out, 0, DS_HID_UPDATE_STATUS_LEN);
    out[0] = state;
    out[1] = error;
    ds_put32(out + 2, received);
    ds_put32(out + 6, size);
}

#endif /* DS_HID_H */
