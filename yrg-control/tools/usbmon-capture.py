#!/usr/bin/env python3
"""Capture USB traffic of the guitar with the kernel usbmon interface."""

import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from yrgctl import capture, midi, usbmon


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--match", default="you rock",
                    help="substring of product/manufacturer (default: 'you rock')")
    ap.add_argument("--vidpid", help="VID:PID, e.g. 21f3:1001")
    ap.add_argument("-o", "--out", default="capture.jsonl")
    ap.add_argument("--bus", type=int)
    ap.add_argument("--dev", type=int)
    ap.add_argument("--any", action="store_true",
                    help="capture every device on the bus (usbmon self-test)")
    ap.add_argument("--text", action="store_true",
                    help="read the legacy text interface (Nt) instead of binary")
    ap.add_argument("--list", action="store_true", help="list USB devices and exit")
    args = ap.parse_args()

    if args.list:
        for d in capture.devices():
            print(f"{d['vid']}:{d['pid']}  bus {d['bus']} dev {d['dev']}  "
                  f"{d['product'] or d['manufacturer'] or '?'}  [{d['path']}]")
        return 0

    if args.any:
        if args.bus:
            bus = args.bus
        else:
            d = capture.find_device(match=args.match, vidpid=args.vidpid)
            if d is None:
                print("device not found; pass --bus N; see --list",
                      file=sys.stderr)
                return 2
            bus = d["bus"]
        dev = None
        label = f"all devices on bus {bus}"
    elif args.bus and args.dev:
        bus, dev, label = args.bus, args.dev, f"{args.bus}:{args.dev}"
    else:
        d = capture.find_device(match=args.match, vidpid=args.vidpid)
        if d is None:
            print("device not found; see --list", file=sys.stderr)
            return 2
        bus, dev = d["bus"], d["dev"]
        label = f"{d['product']} ({d['vid']}:{d['pid']})"

    if os.geteuid() != 0:
        print("usbmon needs root: run with sudo", file=sys.stderr)
        return 3

    try:
        node = usbmon.check_access(bus, text=args.text)
    except usbmon.UsbmonError as e:
        print(f"usbmon: {e}", file=sys.stderr)
        return 3

    where = f"bus {bus}" + ("" if dev is None else f" dev {dev}")
    print(f"device: {label}, {where}")
    print(f"source: {node}")
    print(f"output: {args.out}")
    print("press Ctrl+C to stop the capture")

    decoders = {"in": midi.MidiDecoder(), "out": midi.MidiDecoder()}
    counts = {"in": 0, "out": 0}
    bytes_ = {"in": 0, "out": 0}
    per_dev = {}
    start = time.monotonic()

    with open(args.out, "w", encoding="utf-8") as sink:
        try:
            events = (usbmon.read_events(node, bus=bus, dev=dev) if args.text
                      else usbmon.read_binary(node, bus=bus, dev=dev))
            for ev in events:
                per_dev.setdefault((ev["dev"], ev["dir"]), 0)
                per_dev[(ev["dev"], ev["dir"])] += 1
                counts[ev["dir"]] += 1
                bytes_[ev["dir"]] += len(ev["data"])
                sink.write(json.dumps({"t": round(ev["t"], 6),
                                       "dir": ev["dir"],
                                       "ep": ev["ep"],
                                       "hex": ev["data"].hex(" ")}) + "\n")
                sink.flush()
                for msg in decoders[ev["dir"]].feed(ev["data"]):
                    arrow = "->" if ev["dir"] == "out" else "<-"
                    print(f"{msg and ''}{arrow} {midi.format_event(msg)}")
        except KeyboardInterrupt:
            pass
        except PermissionError:
            print("permission denied while reading usbmon", file=sys.stderr)
            return 3

    elapsed = time.monotonic() - start
    print()
    print(f"captured {elapsed:.1f} s: out {counts['out']} packets / "
          f"{bytes_['out']} bytes, in {counts['in']} packets / "
          f"{bytes_['in']} bytes")
    if per_dev:
        print("devices seen on the bus (dev, dir, packets):")
        for (dnum, direction), n in sorted(per_dev.items()):
            print(f"  dev {dnum:03d} {direction:>3} {n}")
    else:
        print("no usbmon lines matched: the bus produced no traffic or the "
              "filter is wrong; try --any")
    print(f"file: {args.out}")
    if os.geteuid() == 0:
        print(f"file owner is root; fix with: "
              f"sudo chown \"$SUDO_UID:$SUDO_GID\" {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
