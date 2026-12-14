import argparse
import json
import sys
import time

from . import aseq, backend, capture, config, emulator, midi, profile as profiles, usbmon


def _open(args):
    try:
        return backend.open_device(path=getattr(args, "device", None),
                                   match=getattr(args, "match", "you rock"),
                                   prefer=getattr(args, "backend", "auto"))
    except backend.DeviceError as e:
        print(f"no usable MIDI device: {e}", file=sys.stderr)
        return None, None


def _describe(dev):
    if dev.get("backend") == "aseq":
        return f"{dev['name']}  [ALSA sequencer]  {dev['path']}"
    label = dev["name"] or dev.get("id", "")
    card = dev.get("card")
    suffix = f"  card {card}" if card is not None else ""
    return f"{dev['path']}{suffix}  {label}  [rawmidi]"


def cmd_list(args):
    devices = midi.list_devices()
    if not devices:
        print("no rawmidi devices in /dev/snd")
        return 1
    for d in devices:
        print(_describe(d))
    return 0


def cmd_send(args):
    if args.hex:
        data = midi.parse_hex(args.hex)
    else:
        with open(args.file, "rb") as f:
            data = f.read()
    if args.dry_run:
        print(" ".join(f"{b:02X}" for b in data))
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(data)
        print(f"sent {len(data)} bytes to {dev['path']}")
    finally:
        handle.close()
    return 0


def cmd_cc(args):
    data = midi.cc(args.channel, args.controller, args.value)
    if args.dry_run:
        print(" ".join(f"{b:02X}" for b in data))
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(data)
    finally:
        handle.close()
    print(f"CC ch{args.channel} #{args.controller} = {args.value} -> {dev['path']}")
    return 0


def cmd_sysex(args):
    data = midi.sysex(midi.parse_hex(args.bytes))
    if args.dry_run:
        print(" ".join(f"{b:02X}" for b in data))
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(data)
    finally:
        handle.close()
    print(f"sysEx {len(data)} bytes -> {dev['path']}")
    return 0


def _parse_source(text):
    try:
        client, port = text.split(":", 1)
        return int(client, 0), int(port, 0)
    except ValueError:
        raise SystemExit(f"bad source {text!r}, expected CLIENT:PORT")


def _default_sources():
    sources = []
    for c in aseq.clients():
        name = c["name"].lower()
        if "wine" in name and c["ports"]:
            sources.append((c["client"], c["ports"][0]["port"]))
        if "you rock" in name and c["ports"]:
            sources.append((c["client"], c["ports"][0]["port"]))
    return sources


def _drain(handle):
    for _ in range(64):
        if not handle.read(timeout=0.01):
            break


def _sysex_read(handle, message, timeout=1.5, expect=None):
    _drain(handle)
    handle.send(message)
    deadline = time.monotonic() + timeout
    buf = b""
    while time.monotonic() < deadline:
        chunk = handle.read(timeout=0.2)
        if not chunk:
            continue
        buf += chunk
        if b"\xF0" in buf:
            buf = buf[buf.find(b"\xF0"):]
        if len(buf) >= 2 and buf[-1] == 0xF7:
            try:
                reply = config.parse(buf)
            except config.ConfigError:
                buf = b""
                continue
            if expect is None or reply.get("kind") != "reply":
                return reply
            if (reply.get("page"), reply.get("index")) == expect:
                return reply
            buf = b""
    return None


def cmd_param_get(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        reply = _sysex_read(handle, config.request(args.page, args.index),
                            expect=(args.page, args.index))
    finally:
        handle.close()
    if reply is None:
        print("no reply from the device", file=sys.stderr)
        return 2
    values = " ".join(f"{v:02X}" for v in reply["values"])
    print(f"page {args.page:02X} index {args.index:02X}: {values}")
    return 0


def cmd_param_set(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(config.write_param(args.page, args.index, args.value))
        reply = _sysex_read(handle, config.apply(), timeout=1.0)
    finally:
        handle.close()
    print(f"page {args.page:02X} index {args.index:02X} = {args.value:02X}"
          + ("" if reply else "  (нет подтверждения)"))
    return 0


def cmd_preset_store(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(config.save_preset(args.number))
        reply = _sysex_read(handle, config.apply(), timeout=1.0)
    finally:
        handle.close()
    print(f"preset {args.number} saved" + ("" if reply else "  (нет подтверждения)"))
    return 0


def cmd_preset_recall(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        handle.send(config.select_preset(args.number))
        reply = _sysex_read(handle, config.apply(), timeout=1.0)
    finally:
        handle.close()
    print(f"preset {args.number} selected" + ("" if reply else "  (нет подтверждения)"))
    return 0


def cmd_dump(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    rows = {}
    try:
        for page, index, label, kind in config.PARAMS:
            reply = _sysex_read(handle, config.request(page, index), timeout=0.8,
                                   expect=(page, index))
            if reply is None:
                print(f"{page:02X}:{index:02X}  {label:<20} нет ответа")
                continue
            rows[(page, index)] = reply["values"]
            print(f"{page:02X}:{index:02X}  {label:<20} "
                  f"{' '.join(f'{v:02X}' for v in reply['values'])}")
        for page, index, sub in config.SETTINGS:
            reply = _sysex_read(handle, config.request(page, index, [sub]),
                                timeout=0.8)
            if reply is None:
                continue
            rows[(page, index, sub)] = reply["values"]
            print(f"{page:02X}:{index:02X}[{sub}]  custom_tuning{' ' * 8}"
                  f"{' '.join(f'{v:02X}' for v in reply['values'])}")
    finally:
        handle.close()
    print("\nпространство записи (00 <param> <value> F7):")
    for param, label in config.WRITE_PARAMS:
        print(f"  {param:02X}  {label}")
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            json.dump({
                "dump": [[list(k), list(v)] for k, v in rows.items()],
                "map": [{"page": p, "index": i, "label": label, "kind": kind}
                        for p, i, label, kind in config.PARAMS],
                "write_map": [{"param": prm, "label": label}
                              for prm, label in config.WRITE_PARAMS],
            }, f, ensure_ascii=False, indent=2)
        print(f"saved: {args.out}")
    return 0


def cmd_watch(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    prev = {}
    pending = {}
    start = time.monotonic()
    print("меняйте поля в панели — изменения появятся здесь (Ctrl+C для выхода)")
    try:
        while True:
            if args.duration and time.monotonic() - start >= args.duration:
                break
            for page, index, label, kind in config.PARAMS:
                reply = _sysex_read(handle, config.request(page, index),
                                    timeout=0.4, expect=(page, index))
                if reply is None:
                    continue
                key = (page, index)
                values = list(reply["values"])
                old = prev.get(key)
                if old is not None and len(old) != len(values):
                    continue
                if old is not None and old != values:
                    if pending.get(key) == values:
                        before = " ".join(f"{v:02X}" for v in old)
                        after = " ".join(f"{v:02X}" for v in values)
                        print(f"{time.monotonic() - start:7.1f}  {page:02X}:{index:02X}  "
                              f"{label:<20} {before} -> {after}", flush=True)
                        prev[key] = values
                        pending.pop(key, None)
                    else:
                        pending[key] = values
                    continue
                prev[key] = values
                pending.pop(key, None)
            time.sleep(args.interval)
    except KeyboardInterrupt:
        pass
    finally:
        handle.close()
    return 0


def cmd_writes(args):
    records = capture.read_capture(args.file)
    frames = []
    current = None
    for rec in records:
        if rec["dir"] != "out":
            continue
        data = bytes.fromhex(rec["hex"].replace(" ", ""))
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
                frames.append((rec["t"], bytes(current)))
                current = None

    count = 0
    for t, frame in frames:
        if not frame.startswith(config.HEADER):
            continue
        body = frame[4:-1]
        if not body:
            continue
        cmd = body[0]
        if cmd == 0x00 and len(body) >= 3:
            print(f"{t:10.3f}  запись  param {body[1]:02X} = {body[2]:02X}")
            count += 1
        elif cmd == 0x00 and len(body) == 2:
            print(f"{t:10.3f}  применить")
        elif cmd == 0x10 and len(body) == 3:
            print(f"{t:10.3f}  чтение   page {body[1]:02X} index {body[2]:02X}")
        elif cmd == 0x02:
            print(f"{t:10.3f}  пресет   {' '.join(f'{b:02X}' for b in body[1:])}")
    print(f"записей: {count}")
    return 0


def cmd_params(args):
    for page, index, label, kind in config.PARAMS:
        print(f"{page:02X}:{index:02X}  {label:<22} {kind}")
    print("\nпространство записи (00 <param> <value> F7):")
    for param, label in config.WRITE_PARAMS:
        print(f"{param:02X}    {label}")
    return 0


def cmd_diff(args):
    def load(path):
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
        out = {}
        for key, values in data.get("dump", []):
            out[tuple(key)] = values
        return out

    before, after = load(args.before), load(args.after)
    labels = {(p, i): label for p, i, label, _ in config.PARAMS}
    changed = 0
    for key in sorted(set(before) | set(after)):
        old = before.get(key)
        new = after.get(key)
        if old == new:
            continue
        changed += 1
        page, index = key[0], key[1]
        label = labels.get(key, "?")
        fmt = lambda v: "-" if v is None else " ".join(f"{x:02X}" for x in v)
        print(f"{page:02X}:{index:02X}  {label:<20} {fmt(old)}  ->  {fmt(new)}")
    print(f"изменений: {changed}")
    return 0


def cmd_tap(args):
    sources = ([_parse_source(x) for x in args.source] if args.source
               else _default_sources())
    if not sources:
        print("no sequencer sources found; pass --source CLIENT:PORT",
              file=sys.stderr)
        return 2
    try:
        tap = aseq.AseqTap(sources, name=args.name)
    except aseq.AseqError as e:
        print(f"tap: {e}", file=sys.stderr)
        return 2
    print("tapping " + ", ".join(f"{c}:{p}" for c, p in sources))
    start = time.monotonic()
    count = 0
    try:
        with open(args.jsonl, "w", encoding="utf-8") as sink:
            while True:
                if args.duration and time.monotonic() - start >= args.duration:
                    break
                ev = tap.read(timeout=0.2)
                if ev is None:
                    continue
                src, data = ev
                count += 1
                sink.write(json.dumps({"t": round(time.monotonic() - start, 6),
                                       "src": src,
                                       "hex": data.hex(" ")}) + "\n")
                sink.flush()
                print(f"{time.monotonic() - start:7.3f} [{src}] "
                      f"{data.hex(' ').upper()}")
    except KeyboardInterrupt:
        pass
    finally:
        tap.close()
    print(f"captured {count} message(s) -> {args.jsonl}")
    return 0


def cmd_preset(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    program = args.program - 1 if args.one_based else args.program
    if not 0 <= program <= 127:
        print("program must be 0..127", file=sys.stderr)
        return 2
    msg = bytes([0xC0 | (args.channel - 1), program])
    try:
        handle.send(msg)
    finally:
        handle.close()
    print(f"program change {program} -> {dev['path']}")
    return 0


def cmd_monitor(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    sink = open(args.jsonl, "w", encoding="utf-8") if args.jsonl else None
    decoder = midi.MidiDecoder()
    start = time.monotonic()
    print(f"listening on {_describe(dev)} (Ctrl+C to stop)")
    try:
        while True:
            if args.duration and time.monotonic() - start >= args.duration:
                break
            chunk = handle.read(timeout=0.2)
            if not chunk:
                continue
            for ev in decoder.feed(chunk):
                stamp = time.monotonic() - start
                rec = {"t": round(stamp, 3), "hex": chunk.hex(" "), "event": ev}
                print(f"{stamp:8.3f}  {midi.format_event(ev)}")
                if sink:
                    sink.write(json.dumps(rec, ensure_ascii=False) + "\n")
                    sink.flush()
    except KeyboardInterrupt:
        pass
    finally:
        if sink:
            sink.close()
        handle.close()
    return 0


def cmd_probe(args):
    dev, handle = _open(args)
    if handle is None:
        return 2
    decoder = midi.MidiDecoder()
    print(f"device: {_describe(dev)}")
    print("sending universal identity request F0 7E 7F 06 01 F7")
    handle.send(midi.identity_request())
    start = time.monotonic()
    answered = False
    try:
        while time.monotonic() - start < args.timeout:
            chunk = handle.read(timeout=0.1)
            if not chunk:
                continue
            for ev in decoder.feed(chunk):
                print(f"  {time.monotonic() - start:6.3f}  {midi.format_event(ev)}")
                if ev.get("type") == "sysex":
                    answered = True
    finally:
        handle.close()
    if not answered:
        print("no sysEx reply within the timeout")
        print("the device may ignore universal requests or need another mode")
    return 0


def _load_profile(args):
    try:
        return profiles.load(args.profile)
    except profiles.ProfileError as e:
        print(f"profile error: {e}", file=sys.stderr)
        return None


def cmd_set(args):
    prof = _load_profile(args)
    if prof is None:
        return 2
    try:
        msg = prof.parameter(args.param).message(args.value)
    except profiles.ProfileError as e:
        print(f"profile error: {e}", file=sys.stderr)
        return 2
    print(f"{args.param} = {args.value}: " + " ".join(f"{b:02X}" for b in msg))
    if args.dry_run:
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 3
    try:
        handle.send(msg)
    finally:
        handle.close()
    print(f"sent to {dev['path']}")
    return 0


def cmd_play(args):
    prof = _load_profile(args)
    if prof is None:
        return 2
    try:
        action = prof.action(args.action)
    except profiles.ProfileError as e:
        print(f"profile error: {e}", file=sys.stderr)
        return 2
    for msg in action.messages:
        print(" ".join(f"{b:02X}" for b in msg))
    if args.dry_run:
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 3
    try:
        for msg in action.messages:
            handle.send(msg)
            time.sleep(args.delay)
    finally:
        handle.close()
    print(f"{len(action.messages)} message(s) -> {dev['path']}")
    return 0


def cmd_replay(args):
    records = []
    with open(args.file, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            if line.startswith("{"):
                obj = json.loads(line)
                hexed = obj.get("hex") or obj.get("data")
            else:
                hexed = line
            if hexed:
                records.append(midi.parse_hex(hexed))
    if args.dry_run:
        for r in records:
            print(" ".join(f"{b:02X}" for b in r))
        return 0
    dev, handle = _open(args)
    if handle is None:
        return 2
    try:
        for r in records:
            handle.send(r)
            time.sleep(args.delay)
    finally:
        handle.close()
    print(f"replayed {len(records)} record(s) -> {dev['path']}")
    return 0


def cmd_capture_import(args):
    records = capture.read_capture(args.file)
    if not records:
        print("capture file has no usable records", file=sys.stderr)
        return 2
    direction = args.direction
    if direction == "auto":
        direction = "out" if any(r["dir"] == "out" for r in records) else "in"
    try:
        prof, stats = capture.summarize(records, name=args.name,
                                        match=args.match, skip=args.skip,
                                        min_count=args.min_count,
                                        direction=direction)
    except capture.CaptureError as e:
        print(f"capture: {e}", file=sys.stderr)
        return 2
    print(f"records {stats['records']} ({args.direction}: {direction}), "
          f"cc {stats['cc']}, sysex {stats['sysex']}, "
          f"program {stats['program']}, notes {stats['note_events']}, "
          f"{stats['seconds']} s")
    print(f"parameters {len(prof['parameters'])}, actions {len(prof['actions'])}")
    print("\nпространство записи (00 <param> <value> F7):")
    for param, label in config.WRITE_PARAMS:
        print(f"  {param:02X}  {label}")
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            json.dump(prof, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print(f"profile: {args.out}")
    return 0


def cmd_panel(args):
    prof = _load_profile(args)
    if prof is None:
        return 2
    from . import gui
    return gui.run(prof)


def cmd_emulate(args):
    presets = None
    if args.preset_file:
        presets = emulator.load_presets(args.preset_file, args.preset)
    state = emulator.DeviceState(presets=presets, current=args.preset,
                                 count=args.count)
    out = print
    handle = None
    if args.log:
        handle = open(args.log, "w", encoding="utf-8")

        def out(line):
            stamp = time.strftime("%H:%M:%S")
            text = f"{stamp} {line}"
            print(text, flush=True)
            handle.write(text + "\n")
            handle.flush()
    emu = emulator.Emulator(state, name=args.name, out=out)
    print(f"виртуальный YRG: seq client {emu.client}, порт {emu.port}, "
          f"пресет {state.current}")
    try:
        emu.run(args.duration)
    except KeyboardInterrupt:
        pass
    finally:
        emu.close()
        if handle:
            handle.close()
    print(f"запись: {state.writes}, коммитов во флеш: {state.commits}")
    return 0


def build_parser():
    p = argparse.ArgumentParser(
        prog="yrg-control",
        description="Linux control tool for the You Rock Guitar YRG-1000")
    sub = p.add_subparsers(dest="cmd", required=True)

    def add_dev(sp):
        sp.add_argument("-d", "--device", help="rawmidi path, e.g. /dev/snd/midiC3D0")
        sp.add_argument("-m", "--match", default="you rock",
                        help="substring of the device name (default: 'you rock')")
        sp.add_argument("-b", "--backend", choices=("auto", "aseq", "rawmidi"),
                        default="auto",
                        help="transport (default: sequencer, then rawmidi)")

    sp = sub.add_parser("list", help="list rawmidi devices")
    sp.set_defaults(func=cmd_list)

    sp = sub.add_parser("send", help="send raw bytes")
    add_dev(sp)
    g = sp.add_mutually_exclusive_group(required=True)
    g.add_argument("--hex", help='bytes, e.g. "F0 7E 7F 06 01 F7"')
    g.add_argument("--file", help="binary file with bytes")
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_send)

    sp = sub.add_parser("cc", help="send a control change")
    add_dev(sp)
    sp.add_argument("channel", type=int)
    sp.add_argument("controller", type=int)
    sp.add_argument("value", type=int)
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_cc)

    sp = sub.add_parser("sysex", help="send a sysEx message")
    add_dev(sp)
    sp.add_argument("bytes", help='payload or full message, e.g. "7E 7F 06 01"')
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_sysex)

    sp = sub.add_parser("param", help="read or write a configuration parameter")
    add_dev(sp)
    acts = sp.add_subparsers(dest="action", required=True)
    g = acts.add_parser("get", help="read page/index")
    g.add_argument("page", type=lambda x: int(x, 0))
    g.add_argument("index", type=lambda x: int(x, 0))
    g.set_defaults(func=cmd_param_get)
    st = acts.add_parser("set", help="write param/value")
    st.add_argument("page", type=lambda x: int(x, 0))
    st.add_argument("index", type=lambda x: int(x, 0))
    st.add_argument("value", type=lambda x: int(x, 0))
    st.set_defaults(func=cmd_param_set)

    sp = sub.add_parser("preset-store", help="save the current preset")
    add_dev(sp)
    sp.add_argument("number", type=lambda x: int(x, 0))
    sp.set_defaults(func=cmd_preset_store)

    sp = sub.add_parser("preset-recall", help="select a preset over SysEx")
    add_dev(sp)
    sp.add_argument("number", type=lambda x: int(x, 0))
    sp.set_defaults(func=cmd_preset_recall)

    sp = sub.add_parser("dump", help="read every known parameter from the device")
    add_dev(sp)
    sp.add_argument("-o", "--out")
    sp.set_defaults(func=cmd_dump)

    sp = sub.add_parser("watch", help="показывать изменения параметров вживую")
    add_dev(sp)
    sp.add_argument("--interval", type=float, default=1.5)
    sp.add_argument("--duration", type=float, default=0)
    sp.set_defaults(func=cmd_watch)

    sp = sub.add_parser("writes", help="разобрать команды панели из usbmon-дампа")
    sp.add_argument("file")
    sp.set_defaults(func=cmd_writes)

    sp = sub.add_parser("params", help="показать карту параметров")
    sp.set_defaults(func=cmd_params)

    sp = sub.add_parser("diff", help="сравнить два дампа параметров")
    sp.add_argument("before")
    sp.add_argument("after")
    sp.set_defaults(func=cmd_diff)

    sp = sub.add_parser("tap", help="capture messages from sequencer ports")
    sp.add_argument("--source", action="append",
                    help="CLIENT:PORT to listen to, may repeat")
    sp.add_argument("--jsonl", required=True)
    sp.add_argument("--duration", type=float, default=0)
    sp.add_argument("--name", default="yrg-tap")
    sp.set_defaults(func=cmd_tap)

    sp = sub.add_parser("preset", help="select a preset with program change")
    add_dev(sp)
    sp.add_argument("program", type=int, help="program number")
    sp.add_argument("-c", "--channel", type=int, default=1)
    sp.add_argument("--one-based", action="store_true",
                    help="treat the number as 1-based (preset 1 -> program 0)")
    sp.set_defaults(func=cmd_preset)

    sp = sub.add_parser("monitor", help="decode incoming MIDI")
    add_dev(sp)
    sp.add_argument("--duration", type=float, default=0,
                    help="stop after N seconds (0 = until Ctrl+C)")
    sp.add_argument("--jsonl", help="write records to this file")
    sp.set_defaults(func=cmd_monitor)

    sp = sub.add_parser("probe", help="send a universal identity request and listen")
    add_dev(sp)
    sp.add_argument("--timeout", type=float, default=1.5)
    sp.set_defaults(func=cmd_probe)

    sp = sub.add_parser("set", help="set a profile parameter")
    add_dev(sp)
    sp.add_argument("--profile", required=True)
    sp.add_argument("--param", required=True)
    sp.add_argument("--value", required=True, type=int)
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_set)

    sp = sub.add_parser("play", help="run a profile action")
    add_dev(sp)
    sp.add_argument("--profile", required=True)
    sp.add_argument("--action", required=True)
    sp.add_argument("--delay", type=float, default=0.05)
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_play)

    sp = sub.add_parser("replay", help="replay captured messages")
    add_dev(sp)
    sp.add_argument("file")
    sp.add_argument("--delay", type=float, default=0.05)
    sp.add_argument("--dry-run", action="store_true")
    sp.set_defaults(func=cmd_replay)

    sp = sub.add_parser("capture-import",
                        help="turn a usbmon or ALSA-monitor capture into a profile")
    sp.add_argument("file", help="cap.jsonl, usbmon text, or monitor --jsonl output")
    sp.add_argument("-o", "--out", help="write the draft profile here")
    sp.add_argument("--name", default="YRG (captured)")
    sp.add_argument("--match", default="you rock")
    sp.add_argument("--direction", choices=("auto", "in", "out"), default="auto")
    sp.add_argument("--skip", type=float, default=0.0,
                    help="ignore records newer than seconds-after-start")
    sp.add_argument("--min-count", type=int, default=1)
    sp.set_defaults(func=cmd_capture_import)

    sp = sub.add_parser("emulate", help="виртуальный YRG-1000 для проверки панели")
    sp.add_argument("--name", default="iii You Rock Guitar V0.00")
    sp.add_argument("--preset-file", help="дамп параметров для пресета (dump.json)")
    sp.add_argument("--preset", type=int, default=1)
    sp.add_argument("--count", type=int, default=99)
    sp.add_argument("--log", help="писать лог в файл")
    sp.add_argument("--duration", type=float, default=0)
    sp.set_defaults(func=cmd_emulate)

    sp = sub.add_parser("panel", help="open the Tk control panel")
    add_dev(sp)
    sp.add_argument("--profile", required=True)
    sp.set_defaults(func=cmd_panel)

    return p


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.func(args)
    except (ValueError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
