# USB IDs

Every USB vendor/product ID a Deskstrate device presents. The code reads them from
[`components/usb_ids/include/usb_ids.h`](../components/usb_ids/include/usb_ids.h): change
them there, and keep this table in step.

Only a USB **device** presents a VID/PID. The core is only ever a host (for the deck and
the speakers), so it has none; on core rev 2 each host machine also sees a hub, which
carries the hub chip maker's ID. A composite device (audio + HID) has one PID for the whole
device: the interfaces inside it have no IDs of their own.

## Ours: pid.codes test PIDs (VID 0x1209)

> **Test PIDs only.** `1209:0001`–`1209:0010` are reserved by pid.codes for private
> testing. They aren't unique, and they must never be used on a device that is sold or
> given away. Swap them for real PIDs before Deskstrate is published (pid.codes gives one
> per product, free, to open-source projects).

Devices count up from `0001`; debug and tools count down from `0010`. Neither end needs a
reserved block. `0000` isn't a test PID, so it is never used.

| PID | Name in `usb_ids.h` | Device |
| --- | --- | --- |
| `0001` | `DS_PID_HOST` | **Deskstrate**: the composite USB audio + HID device a host machine sees. Today the Mac bridge (`firmware/bridge`), later the core's per-host RP2040s. |
| `0002` | `DS_PID_DECK` | Deck (USB HID device on the core) |
| `0003` | `DS_PID_SPEAKERS` | Speaker board in the sub (USB audio + HID) |
| `0004`… | | next device |
| …`000F` | | next debug tool |
| `0010` | `DS_PID_RECOVERY` | Any device in a firmware update or recovery mode |

Software matches the exact PIDs, never bit patterns or ranges, so moving to real PIDs only
changes `usb_ids.h`.

### bcdDevice

`bcdDevice` is `0xHHPP`: `HH` is the hardware variant and `PP` the HID protocol version.
The Mac bridge and a core RP2040 share `DS_PID_HOST` because the host should treat them
the same; the variant byte (and the identify report) tells them apart. The serial number
string keeps two devices of the same variant apart.

| `HH` | Hardware |
| --- | --- |
| `01` | ESP32-S3 Mac bridge |
| `02` | Per-host RP2040 on core rev 2 |
| `03` | Sub's speaker board, RP2350-Zero (`firmware/sub`, under `DS_PID_SPEAKERS`) |

## Others we look for

| VID:PID | What |
| --- | --- |
| `3434:0831` | The keyboard (Keychron Q3 Max). Stays Keychron's so VIA keeps working. |
| `303A:1001` | An ESP32-S3's built-in USB Serial/JTAG: the old serial bridge, and any board being flashed. |
