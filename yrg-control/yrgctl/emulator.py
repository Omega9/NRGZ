"""Virtual YRG-1000: speaks the vendor SysEx protocol without hardware.

Used to test the official panel (or yrg-control itself) when the guitar is
disconnected.  The state machine is plain Python; the ALSA part only carries
messages to and from subscribers of port 0.
"""

import ctypes as C
import json
import os
import time

from . import aseq, config

ACK = config.HEADER + bytes([0x7E, 0x00, 0x66, 0xF7])
SUBSCRIBERS = 254

# handshake, captured from the real panel start-up (captures/start.bin)
HANDSHAKE_14 = bytes.fromhex("F0 00 01 67 7B 14 77 F7")
SERIAL = bytes.fromhex(
    "F0 00 01 67 7C 00 59 52 47 5F 30 30 30 30 35 38 31 32 00 00 00 00 45 F7")
VERSION = bytes.fromhex("F0 00 01 67 7C 02 01 03 09 08 00 00 00 7B F7")
INFO_16_10 = bytes.fromhex(
    "F0 00 01 67 7C 03 06 16 02 19 32 4B 42 63 03 06 00 00 00 00 00 00 49 F7")

RESET_PRESET = bytes.fromhex("F0 00 01 67 16 18 F7")
RESET_ALL = bytes.fromhex("F0 00 01 67 18 F7")

DEFAULT_PRESET = {
    (0x00, 0x01): [0x01],
    (0x00, 0x03): [0x01, 0x03, 0x00, 0x09, 0x00, 0x00, 0x00],
    (0x00, 0x12): [0x01],
    (0x01, 0x00): [0x01],
    (0x01, 0x01): [0x00],
    (0x01, 0x02): [0x01],
    (0x01, 0x03): [0x3C],
    (0x01, 0x04): [0x02],
    (0x02, 0x00): [0x00],
    (0x02, 0x01): [0x00],
    (0x02, 0x02): [0x04],
    (0x02, 0x04): [0x02],
    (0x03, 0x01): [0x00],
    (0x03, 0x04): [0x02],
    (0x03, 0x05): [0x00],
    (0x04, 0x01): [0x00],
    (0x04, 0x02): [0x0B],
    (0x05, 0x00): [0x00],
    (0x05, 0x01): [0x00],
    (0x05, 0x02): [0x00],
    (0x06, 0x00): [0x00],
    (0x06, 0x02): [0x64],
    (0x07, 0x00): [0x00],
    (0x07, 0x01): [0x0C],
    (0x07, 0x02): [0x02],
    (0x08, 0x00): [0x00],
    (0x08, 0x01): [0x00],
    (0x09, 0x00): [0x00],
    (0x09, 0x01): [0x00],
    (0x0A, 0x00): [0x05],
    (0x0A, 0x01): [0x00],
    (0x0A, 0x02): [0x00],
    (0x0A, 0x03): [0x05] * 6,
    (0x0A, 0x05): [0x00],
    (0x0A, 0x06): [0x06],
    (0x0A, 0x07): [0x00],
    (0x0A, 0x08): [0x01],
    (0x0A, 0x09): [0x01],
    (0x0A, 0x0A): [0x0A, 0x0A, 0x0A, 0x0A, 0x09, 0x08],
}


def reply(page, index, values):
    values = bytes(values[:7]).ljust(7, b"\x00")
    body = config.HEADER[1:] + bytes([0x7B, page & 0x7F, index & 0x7F]) + values
    return (config.HEADER + bytes([0x7B, page & 0x7F, index & 0x7F])
            + values + bytes([config.checksum(body), 0xF7]))


def custom_tuning_reply(sub, notes):
    notes = bytes(notes[:6]).ljust(6, b"\x00")
    payload = bytes([0x01, 0x01, sub & 0x0F]) + notes + b"\x00" * 6
    body = config.HEADER[1:] + bytes([0x7B, 0x05, 0x20]) + payload
    return (config.HEADER + bytes([0x7B, 0x05, 0x20])
            + payload + bytes([config.checksum(body), 0xF7]))


class DeviceState:
    """RAM copy, flash presets and the rules that move data between them."""

    def __init__(self, presets=None, current=1, count=99):
        self.count = count
        self.flash = {n: {} for n in range(1, count + 1)}
        if presets:
            for number, params in presets.items():
                number = int(number)
                if 1 <= number <= count:
                    self.flash[number] = {tuple(k): list(v) for k, v in params.items()}
        self.current = current
        self.ram = {k: list(v) for k, v in self.flash[current].items()}
        self.custom_tuning = [[0x28, 0x2D, 0x32, 0x37, 0x3B, 0x40]
                              for _ in range(9)]
        self.writes = 0
        self.commits = 0
        self._last_commit = 0.0
        self.info = [0] * 7
        raw = os.environ.get("YRG_INFO", "")
        if raw:
            self.info = [int(x, 16) for x in raw.replace(",", " ").split()]

    def read(self, page, index):
        return self.ram.get((page, index), [0] * 7)

    def write(self, page, index, values):
        self.ram[(page, index)] = list(values)
        self.writes += 1

    def apply(self):
        return None

    def select(self, number):
        self.current = number
        self.ram = {k: list(v) for k, v in self.flash[number].items()}

    def reset(self):
        self.ram = {k: list(v) for k, v in DEFAULT_PRESET.items()}

    def reset_all(self):
        self.reset()
        for number in self.flash:
            self.flash[number] = {k: list(v) for k, v in DEFAULT_PRESET.items()}

    def commit(self, cooldown=1.0):
        now = time.monotonic()
        if now - self._last_commit < cooldown:
            return False
        self._last_commit = now
        self.flash[self.current] = {k: list(v) for k, v in self.ram.items()}
        self.commits += 1
        return True

    def handle(self, message):
        """Return the replies (bytes) for one received MIDI message."""
        msg = bytes(message)
        if msg[:1] == b"\xf0":
            return self._sysex(msg)
        if msg and msg[0] & 0xF0 == 0xB0 and len(msg) >= 3:
            if msg[1] in (121, 123):
                self.commit()
            return []
        return []

    def _sysex(self, msg):
        if not msg.endswith(b"\xf7") or not msg.startswith(config.HEADER):
            return []
        cmd = msg[4] if len(msg) > 4 else None
        if cmd == 0x14 and len(msg) >= 6:
            return [HANDSHAKE_14]
        if msg == RESET_PRESET:
            self.reset()
            return [ACK]
        if msg == RESET_ALL:
            self.reset_all()
            return [ACK]
        if cmd == 0x16 and len(msg) >= 6:
            if msg[5] == 0x11:
                return [SERIAL]
            if msg[5] == 0x10:
                return [INFO_16_10]
            return [ACK]
        if cmd == 0x1A:
            return [VERSION]
        if cmd == 0x10 and len(msg) >= 7:
            page, index = msg[5], msg[6]
            if page == 0x05 and index == 0x20:
                sub = max(0, min(8, msg[7] if len(msg) >= 8 else 0))
                return [custom_tuning_reply(sub, self.custom_tuning[sub])]
            return [reply(page, index, self.read(page, index))]
        if cmd == 0x00 and len(msg) >= 6:
            sub = msg[5]
            if sub == 0x10:
                self.apply()
                return [ACK]
            if sub == 0x01 and len(msg) >= 7:
                self.select(msg[6])
                return [ACK]
        if cmd == 0x02 and len(msg) >= 7:
            return [ACK]
        if len(msg) >= 16 and msg[4] == 0x05 and msg[5] == 0x20:
            sub = max(0, min(8, msg[6]))
            self.custom_tuning[sub] = list(msg[7:13])
            self.writes += 1
            return [ACK]
        if len(msg) >= 7:
            page, index = msg[4], msg[5]
            self.write(page, index, msg[6:-1])
            return [ACK]
        return []


def load_presets(path, number=1):
    """Load one preset's parameter dump saved by `yrg-control dump`."""
    with open(path, "r", encoding="utf-8") as f:
        data = json.load(f)
    params = {}
    for addr, values in data.get("dump", []):
        if len(addr) == 2:
            params[tuple(addr)] = list(values)
    return {number: params}


class Emulator:
    """ALSA sequencer client that behaves like the guitar's MIDI port."""

    def __init__(self, state=None, name="iii You Rock Guitar V0.00", out=print):
        self.lib = aseq._load()
        self.seq = C.c_void_p()
        aseq._check(self.lib.snd_seq_open(C.byref(self.seq), b"default",
                                          aseq.SND_SEQ_OPEN_DUPLEX, 1),
                    "snd_seq_open")
        aseq._check(self.lib.snd_seq_set_client_name(self.seq, name.encode()),
                    "set_client_name")
        caps = (aseq.PORT_CAP_READ | aseq.PORT_CAP_WRITE
                | aseq.PORT_CAP_SUBS_READ | aseq.PORT_CAP_SUBS_WRITE
                | aseq.PORT_CAP_DUPLEX)
        self.port = aseq._check(
            self.lib.snd_seq_create_simple_port(
                self.seq, b"You Rock Guitar", caps,
                aseq.PORT_TYPE_MIDI_GENERIC | aseq.PORT_TYPE_APPLICATION),
            "create_simple_port")
        self.client = self.lib.snd_seq_client_id(self.seq)
        self.parser = C.c_void_p()
        aseq._check(self.lib.snd_midi_event_new(4096, C.byref(self.parser)),
                    "midi_event_new")
        self.lib.snd_midi_event_no_status(self.parser, 0)
        self.buf = (C.c_ubyte * 4096)()
        self.state = state or DeviceState()
        self.out = out
        self.closed = False

    def send(self, data, dest=None):
        src = (C.c_ubyte * len(data)).from_buffer_copy(bytes(data))
        pos = 0
        while pos < len(data):
            ev = aseq.Event()
            ptr = C.cast(C.byref(src, pos), C.POINTER(C.c_ubyte))
            n = self.lib.snd_midi_event_encode(self.parser, ptr,
                                               len(data) - pos, C.byref(ev))
            if n <= 0:
                raise aseq.AseqError("cannot encode reply")
            pos += n
            ev.source.client = self.client & 0xFF
            ev.source.port = self.port & 0xFF
            ev.dest.client = SUBSCRIBERS
            ev.dest.port = 0
            ev.queue = aseq.SND_SEQ_QUEUE_DIRECT
            aseq._check(self.lib.snd_seq_event_output(self.seq, C.byref(ev)),
                        "event_output")
        aseq._check(self.lib.snd_seq_drain_output(self.seq), "drain_output")

    def pump(self, timeout=0.5):
        deadline = time.monotonic() + max(timeout, 0.0)
        while True:
            ptr = C.POINTER(aseq.Event)()
            rc = self.lib.snd_seq_event_input(self.seq, C.byref(ptr))
            if rc >= 0 and ptr:
                ev = ptr.contents
                n = self.lib.snd_midi_event_decode(self.parser, self.buf,
                                                   C.c_long(4096), ptr)
                if n > 0:
                    data = bytes(bytearray(self.buf[:n]))
                    self._handle(data, (ev.source.client, ev.source.port))
                continue
            if time.monotonic() >= deadline:
                return
            time.sleep(0.005)

    def _handle(self, data, source=None):
        self.out("<- " + " ".join("%02X" % b for b in data))
        for answer in self.state.handle(data):
            self.out("-> " + " ".join("%02X" % b for b in answer))
            self.send(answer, source)

    def run(self, duration=0):
        deadline = time.monotonic() + duration if duration else None
        while True:
            if deadline is not None and time.monotonic() >= deadline:
                return
            self.pump(0.2)

    def close(self):
        if self.closed:
            return
        self.closed = True
        if self.parser:
            self.lib.snd_midi_event_free(self.parser)
            self.parser = None
        if self.seq:
            self.lib.snd_seq_close(self.seq)
            self.seq = None


def describe(data):
    """Human-readable one-liner for a MIDI message."""
    msg = bytes(data)
    if msg.startswith(config.HEADER):
        try:
            parsed = config.parse(msg)
        except config.ConfigError as e:
            return f"sysEx? {e}"
        if parsed["kind"] == "reply":
            return (f"reply {parsed['page']:02X}:{parsed['index']:02X} = "
                    + " ".join("%02X" % v for v in parsed["values"]))
        return f"sysEx cmd {parsed.get('cmd')}"
    return "midi"
