"""Device discovery and capture-to-profile conversion."""

import glob
import os

from . import midi, usbmon

SKIP_CC = {120, 121, 123, 124, 125, 126, 127}

MONITOR_STATUS = {
    "note_off": 0x80,
    "note_on": 0x90,
    "poly_aftertouch": 0xA0,
    "cc": 0xB0,
    "program": 0xC0,
    "channel_pressure": 0xD0,
    "pitch_bend": 0xE0,
}


class CaptureError(RuntimeError):
    pass


def _read(path):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except OSError:
        return ""


def devices():
    out = []
    for entry in sorted(glob.glob("/sys/bus/usb/devices/*")):
        name = os.path.basename(entry)
        if ":" in name:
            continue
        vid = _read(os.path.join(entry, "idVendor"))
        pid = _read(os.path.join(entry, "idProduct"))
        if not vid or not pid:
            continue
        out.append({
            "sysfs": entry,
            "path": name,
            "vid": vid,
            "pid": pid,
            "bus": int(_read(os.path.join(entry, "busnum")) or 0),
            "dev": int(_read(os.path.join(entry, "devnum")) or 0),
            "product": _read(os.path.join(entry, "product")),
            "manufacturer": _read(os.path.join(entry, "manufacturer")),
        })
    return out


def find_device(match=None, vidpid=None):
    for d in devices():
        if vidpid:
            want = vidpid.lower().replace("0x", "")
            have = f"{d['vid']}:{d['pid']}".lower()
            if want == have:
                return d
            continue
        if match:
            hay = f"{d['product']} {d['manufacturer']} {d['vid']}:{d['pid']}".lower()
            if match.lower() in hay:
                return d
    return None


def _monitor_payload(rec):
    ev = rec.get("event") or {}
    kind = ev.get("type")
    if kind == "sysex":
        hexed = rec.get("hex", "")
        try:
            return bytes.fromhex(hexed.replace(" ", ""))
        except ValueError:
            return b""
    status = MONITOR_STATUS.get(kind)
    if status is None:
        return b""
    ch = max(0, min(15, int(ev.get("channel", 1)) - 1))
    if kind == "note_on":
        return bytes([status | ch, ev["note"], ev["velocity"]])
    if kind == "note_off":
        return bytes([status | ch, ev["note"], ev.get("velocity", 0)])
    if kind == "poly_aftertouch":
        return bytes([status | ch, ev["note"], ev["pressure"]])
    if kind == "cc":
        return bytes([status | ch, ev["controller"], ev["value"]])
    if kind == "program":
        return bytes([status | ch, ev["program"]])
    if kind == "channel_pressure":
        return bytes([status | ch, ev["pressure"]])
    value = int(ev.get("value", 0))
    return bytes([status | ch, value & 0x7F, (value >> 7) & 0x7F])


def _looks_binary(path):
    try:
        with open(path, "rb") as f:
            head = f.read(256)
    except OSError:
        return False
    if not head:
        return False
    text = head.decode("utf-8", "ignore")
    printable = sum(ch.isprintable() or ch in "\r\n\t" for ch in text)
    return printable < len(text) * 0.9


def read_capture(path, dev=None):
    import json
    if _looks_binary(path):
        return [{"t": ev["t"], "dir": ev["dir"], "ep": ev["ep"],
                 "dev": ev["dev"], "hex": ev["data"].hex(" ")}
                for ev in usbmon.read_binary(path, dev=dev)]
    records = []
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            if line.startswith("{"):
                rec = json.loads(line)
                if "event" in rec:
                    payload = _monitor_payload(rec)
                    if payload:
                        records.append({"t": float(rec.get("t", 0)),
                                        "dir": "in",
                                        "ep": 0x82,
                                        "hex": payload.hex(" ")})
                    continue
                records.append({"t": float(rec.get("t", 0)),
                                "dir": rec.get("dir", "out"),
                                "ep": int(rec.get("ep", 0)),
                                "hex": rec.get("hex", "")})
                continue
            ev = usbmon.parse_line(line)
            if ev is None or not ev["data"]:
                continue
            records.append({"t": ev["t"], "dir": ev["dir"], "ep": ev["ep"],
                            "hex": ev["data"].hex(" ")})
    return records


def summarize(records, name="YRG panel (captured)", match="you rock",
              skip=0.0, min_count=1, direction="out"):
    out_records = [r for r in records if r["dir"] == direction and r["hex"]]
    if not out_records:
        raise CaptureError(f"capture has no {'host-to-device' if direction == 'out' else 'device-to-host'} MIDI data")
    t0 = min(r["t"] for r in out_records)
    decoder = midi.MidiDecoder()
    cc_values = {}
    cc_order = []
    sysex = []
    programs = []
    note_events = 0

    for r in out_records:
        if r["t"] - t0 < skip:
            continue
        try:
            payload = bytes.fromhex(r["hex"].replace(" ", ""))
        except ValueError:
            continue
        for ev in decoder.feed(payload):
            t = ev.get("type")
            if t == "cc":
                key = (ev["channel"], ev["controller"])
                if key not in cc_values:
                    cc_values[key] = []
                    cc_order.append(key)
                cc_values[key].append(ev["value"])
            elif t == "sysex":
                sysex.append(ev["data"])
            elif t == "program":
                programs.append((ev["channel"], ev["program"]))
            elif t in ("note_on", "note_off"):
                note_events += 1

    parameters = []
    actions = []
    channels = [k[0] for k, v in cc_values.items() if len(v) > 1]
    channel = max(set(channels), key=channels.count) if channels else 1
    for key in cc_order:
        ch, cc = key
        values = cc_values[key]
        if len(values) < min_count:
            continue
        if cc in SKIP_CC:
            continue
        parameters.append({
            "id": f"cc{cc:03d}_ch{ch}",
            "label": f"CC {cc} ch{ch}",
            "type": "cc",
            "channel": ch,
            "cc": cc,
            "min": 0,
            "max": 127,
            "default": values[-1],
        })
    for cc in sorted({k[1] for k in cc_values if k[1] in SKIP_CC}):
        ch = next(k[0] for k in cc_values if k[1] == cc)
        actions.append({"label": f"CC {cc} ch{ch}",
                        "messages": [bytes([0xB0 | (ch - 1), cc, 0]).hex(" ").upper()]})
    for i, data in enumerate(sysex, 1):
        actions.append({"label": f"SysEx {i} ({len(data)} bytes)",
                        "messages": [data.hex(" ").upper()]})
    for ch, prog in programs:
        actions.append({"label": f"Program {prog} ch{ch}",
                        "messages": [bytes([0xC0 | (ch - 1), prog]).hex(" ").upper()]})

    notes = ("Draft assembled automatically from a capture. "
             "Parameter names are not determined: match CC numbers to the actual "
             "panel controls and rename them.")
    prof = {
        "name": name,
        "device": {"match": match},
        "channel": channel,
        "notes": notes,
        "parameters": parameters,
        "actions": actions,
    }
    stats = {
        "records": len(records),
        "out_records": len(out_records),
        "cc": len(cc_values),
        "sysex": len(sysex),
        "program": len(programs),
        "note_events": note_events,
        "seconds": round(max(r["t"] for r in records) - t0, 3),
    }
    return prof, stats
