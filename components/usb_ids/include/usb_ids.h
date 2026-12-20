/*
 * usb_ids.h - the one place for the USB IDs Deskstrate devices present. Table and
 * rules in docs/usb-ids.md. Plain C, so ESP-IDF, the Pico SDK and the host daemons
 * (Swift through Bridging.h, C++ on Windows) can all include it.
 *
 * Only a USB *device* presents a VID/PID. The core is only ever a USB host (for the
 * deck and the speakers), so it has none of its own; the hub chips on core rev 2 show
 * their maker's IDs.
 *
 * WARNING: 1209:0001-0010 are pid.codes *test* PIDs. They are not unique: anyone may use
 * them for in-house testing, and they must never ship on a device that is sold or given
 * away. Before Deskstrate is published, swap these for real PIDs (pid.codes needs an
 * open-source licence on the repo). Match on the exact DS_PID_* values, never on bit
 * patterns or ranges, so that swap only touches this file.
 *
 * Allocation: devices count up from 0x0001, debug and tools count down from 0x0010, so
 * neither end needs a reserved block. 0x0000 is not a pid.codes test PID; never use it.
 */
#ifndef USB_IDS_H
#define USB_IDS_H

#define DS_USB_VID              0x1209u  /* pid.codes */

/* Devices, counting up. */
#define DS_PID_HOST             0x0001u  /* "Deskstrate": composite USB audio + HID that a
                                          * host machine sees. The Mac bridge now, the core's
                                          * per-host RP2040s later. Same PID for both: the
                                          * host can't tell them apart (see DS_BCD_HW_*). */
#define DS_PID_DECK             0x0002u  /* deck (USB HID on the core) */
#define DS_PID_SPEAKERS         0x0003u  /* speaker board in the sub (USB audio + HID) */

/* Debug and tools, counting down. */
#define DS_PID_RECOVERY         0x0010u  /* any device in a firmware update/recovery mode */

/* bcdDevice = 0xHHPP: HH the hardware variant, PP the HID protocol version. The serial
 * number string keeps two devices of the same variant apart. */
#define DS_BCD_HW_BRIDGE        0x01u    /* ESP32-S3 Mac bridge (firmware/bridge) */
#define DS_BCD_HW_CORE_RP2040   0x02u    /* per-host RP2040 on core rev 2 */
#define DS_BCD_HW_SUB_RP2350    0x03u    /* sub's speaker board, RP2350-Zero (firmware/sub) */
#define DS_BCD(hw, proto)       ((unsigned)(((hw) & 0xFFu) << 8 | ((proto) & 0xFFu)))

#define DS_USB_MANUFACTURER     "Deskstrate"

/* Other IDs Deskstrate software looks for, not ours to change. */
#define KEYCHRON_VID            0x3434u
#define KEYCHRON_PID_Q3_MAX     0x0831u  /* the keyboard; kept so VIA keeps working */
#define ESPRESSIF_VID           0x303Au
#define ESPRESSIF_PID_SERIAL_JTAG 0x1001u /* an ESP32-S3's built-in USB Serial/JTAG (the old
                                           * serial bridge, and any board being flashed) */

#endif /* USB_IDS_H */
