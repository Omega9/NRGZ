"""Raw MIDI access for the YRG-1000 without external dependencies."""

import os
import re
import select
import time

CARD_RE = re.compile(r"^\s*(\d+)\s+\[([^\]]*)\]:\s*(\S+)\s*-\s*(.*)$")
NODE_RE = re.compile(r"^midiC(\d+)D(\d+)$")

REALTIME = {
    0xF8: "clock",
    0xFA: "start",
    0xFB: "continue",
    0xFC: "stop",
    0xFE: "active_sense",
    0xFF: "reset",
}


def _cards():
    info = {}
    try:
        with open("/proc/asound/cards", "r", encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError:
        return info
    for i, line in enumerate(lines):
        m = CARD_RE.match(line)
        if not m:
            continue
        num = int(m.group(1))
        driver = m.group(3)
        name = m.group(4).strip()
        detail = ""
        if i + 1 < len(lines) and lines[i + 1].startswith(" "):
            detail = lines[i + 1].strip()
        info[num] = {"id": m.group(2).strip(), "driver": driver,
                     "name": name, "detail": detail}
    return info


def list_devices():
    cards = _cards()
    out = []
    try:
        names = sorted(os.listdir("/dev/snd"))
    except OSError:
        return out
    for entry in names:
        m = NODE_RE.match(entry)
        if not m:
            continue
        card = int(m.group(1))
        device = int(m.group(2))
        meta = cards.get(card, {})
        out.append({
            "path": os.path.join("/dev/snd", entry),
            "card": card,
            "device": device,
            "id": meta.get("id", ""),
            "name": meta.get("name", ""),
            "detail": meta.get("detail", ""),
        })
    return out


def find_device(path=None, match=None):
    devices = list_devices()
    if path:
        for d in devices:
            if d["path"] == path:
                return d
        return None
    if match:
        needle = match.lower()
        for d in devices:
            hay = " ".join([d["id"], d["name"], d["detail"]]).lower()
            if needle in hay:
                return d
        return None
    return devices[0] if devices else None


class MidiDevice:
    def __init__(self, path):
        self.path = path
        self.fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def send(self, data):
        if not data:
            return 0
        deadline = time.monotonic() + 2.0
        sent = 0
        while sent < len(data):
            try:
                sent += os.write(self.fd, data[sent:])
            except BlockingIOError:
                if time.monotonic() > deadline:
                    raise TimeoutError("midi write timed out") from None
                select.select([], [self.fd], [], 0.05)
        return sent

    def read(self, timeout=0.5, size=4096):
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r:
            return b""
        try:
            return os.read(self.fd, size)
        except BlockingIOError:
            return b""


def data_length(status):
    if 0x80 <= status <= 0xBF or 0xE0 <= status <= 0xEF:
        return 2
    if 0xC0 <= status <= 0xDF:
        return 1
    if status in (0xF1, 0xF3):
        return 1
    if status == 0xF2:
        return 2
    return 0


class MidiDecoder:
    def __init__(self):
        self.status = 0
        self.need = 0
        self.data = []
        self.sysex = None

    def feed(self, chunk):
        events = []
        for b in bytes(chunk):
            if self.sysex is not None:
                self.sysex.append(b)
                if b == 0xF7:
                    events.append({"type": "sysex", "data": bytes(self.sysex)})
                    self.sysex = None
                elif b >= 0x80 and b != 0xF7:
                    events.append({"type": "sysex", "data": bytes(self.sysex),
                                   "truncated": True})
                    self.sysex = bytearray([b]) if b == 0xF0 else None
                continue
            if b == 0xF0:
                self.sysex = bytearray([b])
                self.status = 0
                self.data = []
                continue
            if b >= 0xF8:
                events.append({"type": "realtime",
                               "name": REALTIME.get(b, f"0x{b:02X}")})
                continue
            if b & 0x80:
                self.status = b
                self.data = []
                self.need = data_length(b)
                if self.need == 0:
                    events.append(self._build())
                    self.status = 0
                continue
            if not self.status:
                events.append({"type": "orphan", "byte": b})
                continue
            self.data.append(b)
            if len(self.data) >= self.need:
                events.append(self._build())
                if self.status < 0xF0:
                    self.data = []
                else:
                    self.status = 0
                    self.data = []
                    self.need = 0
        return events

    def _build(self):
        s = self.status
        d = self.data
        ch = (s & 0x0F) + 1
        kind = s & 0xF0
        if kind == 0x80:
            return {"type": "note_off", "channel": ch, "note": d[0], "velocity": d[1]}
        if kind == 0x90:
            t = "note_on" if d[1] > 0 else "note_off"
            return {"type": t, "channel": ch, "note": d[0], "velocity": d[1]}
        if kind == 0xA0:
            return {"type": "poly_aftertouch", "channel": ch,
                    "note": d[0], "pressure": d[1]}
        if kind == 0xB0:
            return {"type": "cc", "channel": ch, "controller": d[0], "value": d[1]}
        if kind == 0xC0:
            return {"type": "program", "channel": ch, "program": d[0]}
        if kind == 0xD0:
            return {"type": "channel_pressure", "channel": ch, "pressure": d[0]}
        if kind == 0xE0:
            return {"type": "pitch_bend", "channel": ch,
                    "value": (d[1] << 7) | d[0]}
        if s == 0xF1:
            return {"type": "mtc_quarter_frame", "value": d[0]}
        if s == 0xF2:
            return {"type": "song_position", "value": (d[1] << 7) | d[0]}
        if s == 0xF3:
            return {"type": "song_select", "value": d[0]}
        if s == 0xF6:
            return {"type": "tune_request"}
        return {"type": "unknown", "status": s, "data": list(d)}


NAMES = {}
try:
    from .names import CC_NAMES, NOTE_NAMES
    NAMES = CC_NAMES
except Exception:
    CC_NAMES, NOTE_NAMES = {}, []


def note_name(n):
    if 0 <= n <= 127:
        return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}"
    return str(n)


def format_event(ev):
    t = ev.get("type")
    if t == "sysex":
        hexed = " ".join(f"{b:02X}" for b in ev["data"])
        extra = " (truncated)" if ev.get("truncated") else ""
        return f"sysex {hexed}{extra}"
    if t == "cc":
        name = CC_NAMES.get(ev["controller"], "")
        label = f" {name}" if name else ""
        return (f"CC ch{ev['channel']} #{ev['controller']}{label}"
                f" = {ev['value']}")
    if t in ("note_on", "note_off"):
        return (f"{t} ch{ev['channel']} {note_name(ev['note'])}"
                f" vel {ev['velocity']}")
    if t == "program":
        return f"program ch{ev['channel']} {ev['program']}"
    if t == "pitch_bend":
        return f"pitch_bend ch{ev['channel']} {ev['value']}"
    if t == "channel_pressure":
        return f"channel_pressure ch{ev['channel']} {ev['pressure']}"
    if t == "poly_aftertouch":
        return (f"poly_aftertouch ch{ev['channel']}"
                f" {note_name(ev['note'])} {ev['pressure']}")
    if t == "realtime":
        return f"realtime {ev['name']}"
    if t in ("mtc_quarter_frame", "song_position", "song_select"):
        return f"{t} {ev['value']}"
    if t == "tune_request":
        return "tune_request"
    if t == "orphan":
        return f"orphan 0x{ev['byte']:02X}"
    return "unknown " + " ".join(f"{b:02X}" for b in ev.get("data", []))


def cc(channel, controller, value):
    _check_channel(channel)
    _check7(controller, "controller")
    _check7(value, "value")
    return bytes([0xB0 | (channel - 1), controller, value])


def program_change(channel, program):
    _check_channel(channel)
    _check7(program, "program")
    return bytes([0xC0 | (channel - 1), program])


def sysex(payload):
    body = bytes(payload)
    if body and body[0] == 0xF0:
        body = body[1:]
    if body and body[-1] == 0xF7:
        body = body[:-1]
    for b in body:
        if b > 0x7F:
            raise ValueError(f"sysEx data byte must be 7-bit, got 0x{b:02X}")
    return bytes([0xF0]) + body + bytes([0xF7])


def _check_channel(ch):
    if not 1 <= ch <= 16:
        raise ValueError("channel must be 1..16")


def _check7(v, what):
    if not 0 <= v <= 127:
        raise ValueError(f"{what} must be 0..127")


def identity_request():
    return bytes([0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7])


def gm_reset():
    return bytes([0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7])


def gm2_on():
    return bytes([0xF0, 0x7E, 0x7F, 0x09, 0x03, 0xF7])


def parse_hex(text):
    cleaned = text.replace(",", " ").replace("0x", " ").replace("0X", " ")
    parts = cleaned.split()
    out = bytearray()
    for p in parts:
        if not 1 <= len(p) <= 2:
            raise ValueError(f"bad hex byte: {p}")
        out.append(int(p, 16))
    return bytes(out)
