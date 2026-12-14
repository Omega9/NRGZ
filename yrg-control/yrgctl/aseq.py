"""ALSA sequencer backend through libasound, no external Python packages."""

import ctypes as C
import os
import re
import time

CLIENT_RE = re.compile(r'^Client\s+(\d+)\s+:\s+"([^"]*)"')
PORT_RE = re.compile(r'^\s+Port\s+(\d+)\s+:\s+"([^"]*)"')

SND_SEQ_OPEN_DUPLEX = 3
SND_SEQ_QUEUE_DIRECT = 253

PORT_CAP_READ = 0x01
PORT_CAP_WRITE = 0x02
PORT_CAP_DUPLEX = 0x10
PORT_CAP_SUBS_READ = 0x20
PORT_CAP_SUBS_WRITE = 0x40
PORT_TYPE_MIDI_GENERIC = 0x02
PORT_TYPE_APPLICATION = 0x100000

EAGAIN = 11


class AseqError(RuntimeError):
    pass


class _RealTime(C.Structure):
    _fields_ = [("tv_sec", C.c_uint), ("tv_nsec", C.c_uint)]


class _Timestamp(C.Union):
    _fields_ = [("tick", C.c_uint), ("time", _RealTime)]


class _Addr(C.Structure):
    _fields_ = [("client", C.c_ubyte), ("port", C.c_ubyte)]


class _Ext(C.Structure):
    _fields_ = [("len", C.c_uint), ("ptr", C.c_void_p)]


class _Note(C.Structure):
    _fields_ = [("channel", C.c_ubyte), ("note", C.c_ubyte),
                ("velocity", C.c_ubyte), ("off_velocity", C.c_ubyte),
                ("duration", C.c_uint)]


class _Ctrl(C.Structure):
    _fields_ = [("channel", C.c_ubyte), ("unused", C.c_ubyte * 3),
                ("param", C.c_uint), ("value", C.c_int)]


class _Data(C.Union):
    _fields_ = [("note", _Note), ("ctrl", _Ctrl),
                ("raw8", C.c_ubyte * 12), ("ext", _Ext)]


class Event(C.Structure):
    _fields_ = [("type", C.c_ubyte), ("flags", C.c_ubyte),
                ("tag", C.c_ubyte), ("queue", C.c_ubyte),
                ("time", _Timestamp),
                ("source", _Addr), ("dest", _Addr),
                ("data", _Data)]


_lib = None
_parser = None
_parser_seq = None


def _setup(lib):
    lib.snd_seq_open.argtypes = [C.POINTER(C.c_void_p), C.c_char_p, C.c_int, C.c_int]
    lib.snd_seq_set_client_name.argtypes = [C.c_void_p, C.c_char_p]
    lib.snd_seq_client_id.argtypes = [C.c_void_p]
    lib.snd_seq_client_id.restype = C.c_int
    lib.snd_seq_create_simple_port.argtypes = [C.c_void_p, C.c_char_p, C.c_uint, C.c_uint]
    lib.snd_seq_create_simple_port.restype = C.c_int
    lib.snd_seq_connect_to.argtypes = [C.c_void_p, C.c_int, C.c_int, C.c_int]
    lib.snd_seq_connect_from.argtypes = [C.c_void_p, C.c_int, C.c_int, C.c_int]
    lib.snd_seq_event_output.argtypes = [C.c_void_p, C.POINTER(Event)]
    lib.snd_seq_drain_output.argtypes = [C.c_void_p]
    lib.snd_seq_event_input.argtypes = [C.c_void_p, C.POINTER(C.POINTER(Event))]
    lib.snd_seq_event_input.restype = C.c_int
    lib.snd_seq_close.argtypes = [C.c_void_p]
    lib.snd_midi_event_new.argtypes = [C.c_size_t, C.POINTER(C.c_void_p)]
    lib.snd_midi_event_no_status.argtypes = [C.c_void_p, C.c_int]
    lib.snd_midi_event_encode.argtypes = [C.c_void_p, C.POINTER(C.c_ubyte),
                                          C.c_long, C.POINTER(Event)]
    lib.snd_midi_event_encode.restype = C.c_long
    lib.snd_midi_event_decode.argtypes = [C.c_void_p, C.POINTER(C.c_ubyte),
                                          C.c_long, C.POINTER(Event)]
    lib.snd_midi_event_decode.restype = C.c_long
    lib.snd_midi_event_free.argtypes = [C.c_void_p]


def _load():
    global _lib
    if _lib is not None:
        return _lib
    last = None
    for name in ("libasound.so.2", "libasound.so"):
        try:
            lib = C.CDLL(name)
            break
        except OSError as e:
            last = e
    else:
        raise AseqError(f"libasound not available: {last}")
    if C.sizeof(Event) != 32:
        raise AseqError(f"unexpected snd_seq_event_t size {C.sizeof(Event)}")
    _setup(lib)
    _lib = lib
    return lib


def _err(what, code):
    return AseqError(f"{what} failed: {code}")


def _check(code, what):
    if code < 0:
        raise _err(what, code)
    return code


def clients():
    try:
        with open("/proc/asound/seq/clients", "r", encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError:
        return []
    out = []
    current = None
    for line in lines:
        m = CLIENT_RE.match(line)
        if m:
            current = {"client": int(m.group(1)), "name": m.group(2), "ports": []}
            out.append(current)
            continue
        m = PORT_RE.match(line)
        if m and current is not None:
            current["ports"].append({"port": int(m.group(1)), "name": m.group(2)})
    return out


def find_port(match):
    needle = match.lower()
    for c in clients():
        if needle in c["name"].lower():
            ports = c["ports"]
            if ports:
                return {"client": c["client"], "port": ports[0]["port"],
                        "name": c["name"], "port_name": ports[0]["name"]}
    return None


class AseqTap:
    def __init__(self, sources, name="yrg-tap"):
        self.lib = _load()
        self.seq = C.c_void_p()
        _check(self.lib.snd_seq_open(C.byref(self.seq), b"default",
                                     SND_SEQ_OPEN_DUPLEX, 1), "snd_seq_open")
        _check(self.lib.snd_seq_set_client_name(self.seq, name.encode()),
               "set_client_name")
        caps = PORT_CAP_READ | PORT_CAP_WRITE | PORT_CAP_SUBS_READ | PORT_CAP_SUBS_WRITE
        self.port = _check(self.lib.snd_seq_create_simple_port(
            self.seq, b"tap", caps,
            PORT_TYPE_MIDI_GENERIC | PORT_TYPE_APPLICATION), "create_simple_port")
        self.sources = []
        for src in sources:
            cl, po = src
            _check(self.lib.snd_seq_connect_from(self.seq, self.port, cl, po),
                   "connect_from")
            self.sources.append((cl, po))
        self.parser = C.c_void_p()
        _check(self.lib.snd_midi_event_new(4096, C.byref(self.parser)),
               "midi_event_new")
        self.lib.snd_midi_event_no_status(self.parser, 0)
        self.buf = (C.c_ubyte * 65536)()
        self.closed = False

    def read(self, timeout=0.5):
        deadline = time.monotonic() + max(timeout, 0.0)
        while True:
            ptr = C.POINTER(Event)()
            rc = self.lib.snd_seq_event_input(self.seq, C.byref(ptr))
            if rc >= 0 and ptr:
                ev = ptr.contents
                n = self.lib.snd_midi_event_decode(self.parser, self.buf,
                                                   C.c_long(65536), ptr)
                if n > 0:
                    return int(ev.source.client), bytes(bytearray(self.buf[:n]))
                ext = ev.data.ext
                if 0 < ext.len <= 65536 and ext.ptr:
                    raw = C.string_at(ext.ptr, ext.len)
                    if raw:
                        return int(ev.source.client), raw
                continue
            if time.monotonic() >= deadline:
                return None
            time.sleep(0.005)

    def close(self):
        if self.closed:
            return
        try:
            self.lib.snd_seq_close(self.seq)
        finally:
            self.closed = True


class AseqDevice:
    def __init__(self, match="you rock", name="yrg-control"):
        self.lib = _load()
        self.seq = C.c_void_p()
        _check(self.lib.snd_seq_open(C.byref(self.seq), b"default",
                                     SND_SEQ_OPEN_DUPLEX, 1), "snd_seq_open")
        _check(self.lib.snd_seq_set_client_name(self.seq, name.encode()), "set_client_name")
        self.dest = find_port(match)
        if self.dest is None:
            self.lib.snd_seq_close(self.seq)
            raise AseqError(f"no ALSA sequencer port matching {match!r}")
        self.client_id = self.lib.snd_seq_client_id(self.seq)
        caps = PORT_CAP_READ | PORT_CAP_WRITE | PORT_CAP_SUBS_READ | PORT_CAP_SUBS_WRITE
        self.port = _check(self.lib.snd_seq_create_simple_port(
            self.seq, b"io", caps,
            PORT_TYPE_MIDI_GENERIC | PORT_TYPE_APPLICATION), "create_simple_port")
        _check(self.lib.snd_seq_connect_to(self.seq, self.port,
                                           self.dest["client"], self.dest["port"]),
               "connect_to")
        self.lib.snd_seq_connect_from(self.seq, self.port,
                                      self.dest["client"], self.dest["port"])
        self.parser = C.c_void_p()
        _check(self.lib.snd_midi_event_new(4096, C.byref(self.parser)), "midi_event_new")
        self.lib.snd_midi_event_no_status(self.parser, 0)
        self.buf = (C.c_ubyte * 4096)()
        self.closed = False

    def describe(self):
        return (f"seq client {self.dest['client']}:{self.dest['port']}"
                f"  {self.dest['name']}")

    def send(self, data):
        data = bytes(data)
        if not data:
            return 0
        src = (C.c_ubyte * len(data)).from_buffer_copy(data)
        pos = 0
        while pos < len(data):
            ev = Event()
            ptr = C.cast(C.byref(src, pos), C.POINTER(C.c_ubyte))
            n = self.lib.snd_midi_event_encode(self.parser, ptr,
                                               len(data) - pos, C.byref(ev))
            if n < 0:
                raise _err("encode", n)
            if n == 0:
                raise AseqError("incomplete MIDI message")
            pos += n
            if ev.type:
                self._output(ev)
        return len(data)

    def _output(self, ev):
        ev.source.client = self.client_id & 0xFF
        ev.source.port = self.port & 0xFF
        ev.dest.client = self.dest["client"] & 0xFF
        ev.dest.port = self.dest["port"] & 0xFF
        ev.queue = SND_SEQ_QUEUE_DIRECT
        _check(self.lib.snd_seq_event_output(self.seq, C.byref(ev)), "event_output")
        _check(self.lib.snd_seq_drain_output(self.seq), "drain")

    def read(self, timeout=0.5, size=4096):
        deadline = time.monotonic() + max(timeout, 0.0)
        while True:
            ptr = C.POINTER(Event)()
            rc = self.lib.snd_seq_event_input(self.seq, C.byref(ptr))
            if rc >= 0 and ptr:
                n = self.lib.snd_midi_event_decode(self.parser, self.buf,
                                                   C.c_long(4096), ptr)
                if n > 0:
                    return bytes(bytearray(self.buf[:n]))
                if n < 0:
                    raise _err("decode", n)
                continue
            if rc not in (-EAGAIN, -11) and rc < 0:
                raise _err("event_input", rc)
            if time.monotonic() >= deadline:
                return b""
            time.sleep(0.01)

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

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
