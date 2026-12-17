# USB HID reports

The reports of **Deskstrate**, the composite USB audio + HID device a host machine sees
(`1209:0001`, [usb-ids.md](usb-ids.md)). Today that's the Mac bridge (`firmware/bridge`);
on core rev 2 it's the per-host RP2040. The layout lives in
[`components/ds_hid/include/ds_hid.h`](../components/ds_hid/include/ds_hid.h), shared by
the firmware and the host daemons. The deck and the speakers will get their own reports on
their own PIDs.

**In** and **out** are from the host's side: in = device → host, out = host → device.

## Interfaces

| Interface | What |
| --- | --- |
| USB audio (UAC2) | A 48 kHz stereo speaker called "Deskstrate", with volume and mute. The host's volume and mute come to the device as UAC control requests. The device passes the stream on untouched and reports the level, which is applied downstream. |
| HID: Consumer Control | Report ID 1, in, 2 bytes: one 16-bit usage, 0 = released. Volume up `E9`, down `EA`, mute `E2`, play/pause `CD`. The OS handles these itself, like a keyboard's media keys. |
| HID: vendor, usage page `0xFF44` | Report IDs 2–5 below. Only the Deskstrate daemon opens it. |

The two HID parts are separate interfaces so the daemon only opens the vendor one (no
Input Monitoring prompt on macOS). The vendor interface has no OUT endpoint: the host sends
REQUEST with SET_REPORT on the control pipe.

## Vendor reports

| ID | Dir | Bytes | Report |
| --- | --- | --- | --- |
| 2 | in | 6 | **STATE**: the core's state, sent on every change |
| 3 | out | 6 | **REQUEST**: what the host wants, same layout, `-` = leave alone |
| 4 | in | 63 | **LOG**: one log line from the device, text, zero-padded |
| 5 | feature | 16 | **IDENTIFY**: `[0]` hardware (`01` bridge, `02` core RP2040), `[1]` protocol version, `[2..15]` build, zero-padded |
| 6 | out | 1031 | **UPDATE**: firmware update, below |
| 7 | feature | 16 | **UPDATE_STATUS**: `[0]` state (`I` idle, `R` receiving, `K` done and restarting, `X` failed), `[1]` error, `[2..5]` bytes received, `[6..9]` image size |

STATE and REQUEST payload:

| Byte | Field |
| --- | --- |
| 0–3 | Left monitor, right monitor, HID hub, media hub: the `kvm_proto.h` slot letters (`P` `M` `G` `X`, lower case = asleep, `^` `~`, `1` `2`, `-`) |
| 4 | PC volume |
| 5 | Mac volume |

A volume byte is `0xFF` for unknown, otherwise the level 0–100 with bit 7 (`0x80`) set
when muted. For example `KS pmPM 42% 07/` is `70 6D 50 4D 2A 87`.

## Firmware update

Over the same vendor interface, so it needs no driver on any OS (standard USB DFU would
need WinUSB on Windows). UPDATE payload, little-endian:

| Byte | `B` begin | `D` data | `E` end | `A` abort |
| --- | --- | --- | --- | --- |
| 0 | `B` | `D` | `E` | `A` |
| 1–4 | image size | chunk offset | | |
| 5–6 | | chunk length (1–1024) | | |
| 7… | | chunk | | |

Chunks go in order from offset 0. Each UPDATE is a SET_REPORT on the control pipe, and the
device takes the next one only after writing the last, so the host just sends them one
after another. `E` makes the device check the whole image (its own image check, and that
the image is for this device), make it the boot image, and restart into it; the device's
usual rollback still applies. The host reads UPDATE_STATUS to see progress and the result
(`enum ds_upd_error` in `ds_hid.h`).

## Volume

The host owns its volume; Deskstrate only nudges it and watches.

- **Nudging:** Consumer Control key presses, like the buttons on USB speakers. They change
  the host's current output, which may not be Deskstrate.
- **Reading:** while Deskstrate is the host's output, the host sends its level and mute
  to the device over USB audio. Otherwise the daemon reads the host's output and sends its
  own volume byte in a REQUEST.
- There's no volume-step (`KV`) report: whoever wants a step tells the device, which
  presses the key.
- Later experiment: the UAC2 status interrupt (the device changes its level and tells
  the host, which reads it back and moves its slider).
