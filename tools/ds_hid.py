#!/usr/bin/env python3
"""Talks to a "Deskstrate" host device (the bridge now) over its vendor HID interface,
from any PC: identify it, watch its STATE and LOG reports, or flash it over USB. The
reports are in docs/usb-hid.md and components/ds_hid/include/ds_hid.h.

Needs hidapi: `pip install hidapi` (on the bench PC, into PlatformIO's Python or a venv).

    ds_hid.py identify                 hw, protocol and build
    ds_hid.py log                      print LOG and STATE reports until Ctrl+C
    ds_hid.py update <firmware.bin>    flash it (firmware/bridge/build/deskstrate_bridge.bin,
                                       or deskstrate_bridge.bin from a release)
    --serial <MAC>                     pick one device when several are plugged in
"""
import argparse
import struct
import sys
import time

import hid

VID, PID = 0x1209, 0x0001          # usb_ids.h DS_USB_VID, DS_PID_HOST
USAGE_PAGE = 0xFF44                # ds_hid.h DS_HID_USAGE_PAGE
RID_STATE, RID_LOG, RID_IDENTIFY, RID_UPDATE, RID_UPDATE_STATUS = 2, 4, 5, 6, 7
IDENTIFY_LEN, UPDATE_STATUS_LEN = 16, 16
UPD_CHUNK, UPD_HEADER = 1024, 7
UPDATE_LEN = UPD_HEADER + UPD_CHUNK
ERRORS = ["ok", "not started", "chunk out of order", "image too big for the update slot",
          "flash write failed", "bad image", "firmware for another device", "bad command"]


def open_device(serial):
    found = [d for d in hid.enumerate(VID, PID) if d["usage_page"] == USAGE_PAGE
             and (serial is None or (d["serial_number"] or "").upper() == serial.upper())]
    if len(found) != 1:
        sys.exit("no Deskstrate device found" if not found else
                 f"{len(found)} Deskstrate devices found: pick one with --serial "
                 + ", ".join(d["serial_number"] for d in found))
    dev = hid.device()
    dev.open_path(found[0]["path"])
    return dev, found[0]["serial_number"]


def feature(dev, rid, length):
    data = bytes(dev.get_feature_report(rid, length + 1))
    if len(data) > length and data[0] == rid:
        data = data[1:]
    return data


def identify(dev):
    d = feature(dev, RID_IDENTIFY, IDENTIFY_LEN)
    build = d[2:].split(b"\0")[0].decode(errors="replace")
    return f"hw {d[0]}, protocol {d[1]}, {build}"


def status(dev):
    d = feature(dev, RID_UPDATE_STATUS, UPDATE_STATUS_LEN)
    state, err, received, size = struct.unpack_from("<BBII", d)
    return chr(state), err, received, size


def send(dev, payload):
    report = bytes([RID_UPDATE]) + payload.ljust(UPDATE_LEN, b"\0")
    return dev.write(report) == len(report)


def cmd_update(dev, path):
    image = open(path, "rb").read()
    if not image:
        sys.exit(f"{path} is empty")

    def failed():
        try:
            state, err, _, _ = status(dev)
            if state == "X":
                return f"device refused the update: {ERRORS[err] if err < len(ERRORS) else err}"
        except OSError:
            pass
        return "the device stopped answering"

    start = time.monotonic()
    if not send(dev, b"B" + struct.pack("<I", len(image))):
        sys.exit(failed())
    last = -1
    for offset in range(0, len(image), UPD_CHUNK):
        chunk = image[offset:offset + UPD_CHUNK]
        if not send(dev, b"D" + struct.pack("<IH", offset, len(chunk)) + chunk):
            msg = failed()
            send(dev, b"A")
            sys.exit(msg)
        pct = (offset + len(chunk)) * 100 // len(image)
        if pct // 10 != last // 10:
            print(f"{pct}% ({offset + len(chunk)} of {len(image)} bytes)")
            last = pct
    if not send(dev, b"E"):
        sys.exit(failed())
    state, err, _, _ = status(dev)
    if state != "K":
        sys.exit(failed())
    print(f"done in {time.monotonic() - start:.1f} s: it is restarting into the new firmware")


def cmd_log(dev):
    while True:
        r = bytes(dev.read(64, 1000))
        if not r:
            continue
        if r[0] == RID_LOG:
            text = r[1:].split(b"\0")[0].decode(errors="replace")
            if text:
                print(text, end="" if text.endswith("\n") else "\n", flush=True)
        elif r[0] == RID_STATE and len(r) >= 7:
            vol = lambda v: "?" if v == 0xFF else f"{v & 0x7F}%{' muted' if v & 0x80 else ''}"
            print(f"STATE {r[1:5].decode(errors='replace')} PC {vol(r[5])} Mac {vol(r[6])}", flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--serial")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("identify")
    sub.add_parser("log")
    u = sub.add_parser("update")
    u.add_argument("image")
    a = p.parse_args()

    dev, sn = open_device(a.serial)
    print(f"device {sn} ({identify(dev)})", flush=True)
    try:
        if a.cmd == "update":
            cmd_update(dev, a.image)
        elif a.cmd == "log":
            cmd_log(dev)
    except KeyboardInterrupt:
        pass
    finally:
        dev.close()


if __name__ == "__main__":
    main()
