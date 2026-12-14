"""Parser and reader for the kernel usbmon text interface."""

import os
import re
import struct

LINE_RE = re.compile(
    r"^\s*([0-9a-fA-F]+)\s+(\d+)\s+([CS])\s+([A-Za-z]{2}):(\d+):(\d+):(\d+)"
    r"\s+(-?\d+)(?::\d+)?\s+(\d+)(?:\s*=\s*(.*))?$"
)

DEBUGFS = "/sys/kernel/debug/usb/usbmon"


class UsbmonError(RuntimeError):
    pass


def parse_line(line):
    m = LINE_RE.match(line)
    if not m:
        return None
    tag, ts, event, kind, bus, dev, ep, status, length, data = m.groups()
    if event not in ("C", "S"):
        return None
    payload = b""
    if data:
        try:
            payload = b""
            for token in data.split():
                if len(token) == 8:
                    payload += bytes.fromhex(token)
                else:
                    payload += bytes([int(token, 16)])
        except ValueError:
            return None
    return {
        "tag": tag,
        "t": int(ts) / 1e6,
        "dir": "in" if kind.endswith("i") else "out",
        "kind": kind,
        "bus": int(bus),
        "dev": int(dev),
        "ep": int(ep),
        "status": int(status),
        "length": int(length),
        "data": payload,
    }


def usbmon_node(bus, text=True):
    suffix = "t" if text else "u"
    return os.path.join(DEBUGFS, f"{bus}{suffix}")


def check_access(bus, text=False):
    node = usbmon_node(bus, text=text)
    if not os.path.isdir(DEBUGFS):
        raise UsbmonError(
            "usbmon is not available: run 'sudo modprobe usbmon' "
            "and make sure debugfs is mounted on /sys/kernel/debug")
    if not os.path.exists(node):
        raise UsbmonError(f"{node} does not exist; is bus {bus} valid?")
    if not os.access(node, os.R_OK):
        raise UsbmonError(f"{node} is not readable; run this as root")
    return node


BINARY_HEADER = struct.Struct("<Q4BH2BqiiII8s")


def parse_binary_record(head, payload=b""):
    if len(head) != BINARY_HEADER.size:
        return None
    (tag, etype, xfer, epnum, devnum, busnum, flag_setup, flag_data,
     ts_sec, ts_usec, status, len_urb, len_cap, setup) = BINARY_HEADER.unpack(head)
    if etype != ord("C"):
        return None
    if epnum & 0x80:
        direction = "in"
    else:
        direction = "out"
    if xfer == ord("I"):
        return None
    return {
        "tag": f"{tag:x}",
        "t": ts_sec + ts_usec / 1e6,
        "dir": direction,
        "kind": "Bi" if direction == "in" else "Bo",
        "bus": busnum,
        "dev": devnum,
        "ep": epnum & 0x0F,
        "status": status,
        "length": len_urb,
        "data": bytes(payload),
    }


def read_binary(path, bus=None, dev=None):
    with open(path, "rb") as f:
        while True:
            head = f.read(BINARY_HEADER.size)
            if len(head) < BINARY_HEADER.size:
                return
            fields = BINARY_HEADER.unpack(head)
            len_cap = fields[12]
            if len_cap > 0x10000:
                return
            payload = f.read(len_cap) if len_cap else b""
            if len(payload) < len_cap:
                return
            ev = parse_binary_record(head, payload)
            if ev is None or not ev["data"]:
                continue
            if bus is not None and ev["bus"] != bus:
                continue
            if dev is not None and ev["dev"] != dev:
                continue
            yield ev


def read_events(path, bus=None, dev=None, stop=None):
    with open(path, "r", encoding="ascii", errors="replace") as f:
        for line in f:
            ev = parse_line(line)
            if ev is None:
                continue
            if bus is not None and ev["bus"] != bus:
                continue
            if dev is not None and ev["dev"] != dev:
                continue
            if not ev["data"]:
                continue
            yield ev
            if stop is not None and stop():
                return


def usb_midi_frames(payloads):
    """Assemble MIDI messages from USB-MIDI event packets (4 bytes per packet)."""
    frames = []
    current = None
    for payload in payloads:
        data = bytes(payload)
        for off in range(0, len(data) - len(data) % 4, 4):
            pkt = data[off:off + 4]
            cin = pkt[0] & 0x0F
            if cin == 0x4:
                if current is None:
                    current = bytearray()
                current.extend(pkt[1:4])
            elif cin in (0x5, 0x6, 0x7):
                count = {0x5: 1, 0x6: 2, 0x7: 3}[cin]
                if current is None:
                    current = bytearray()
                current.extend(pkt[1:1 + count])
                frames.append(bytes(current))
                current = None
            elif cin in (0x8, 0x9, 0xA, 0xB, 0xC, 0xD, 0xE):
                count = 2 if cin in (0xC, 0xD) else 3
                frames.append(bytes(pkt[1:1 + count]))
    return frames
