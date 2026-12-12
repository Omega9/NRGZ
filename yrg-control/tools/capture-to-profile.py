#!/usr/bin/env python3
"""Turn a usbmon capture into a yrg-control profile draft."""

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from yrgctl import capture


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("capture", help="capture.jsonl or raw usbmon text")
    ap.add_argument("-o", "--out", help="profile path (default: stdout)")
    ap.add_argument("--name", default="YRG panel (captured)")
    ap.add_argument("--match", default="you rock")
    ap.add_argument("--skip", type=float, default=0.0,
                    help="ignore the first N seconds (startup burst)")
    ap.add_argument("--min-count", type=int, default=1,
                    help="keep a CC only if seen at least N times")
    args = ap.parse_args()

    records = capture.read_capture(args.capture)
    if not records:
        print("no records in capture", file=sys.stderr)
        return 2
    try:
        prof, stats = capture.summarize(records, name=args.name,
                                        match=args.match,
                                        skip=args.skip,
                                        min_count=args.min_count)
    except capture.CaptureError as e:
        print(f"capture: {e}", file=sys.stderr)
        return 2

    print(f"records: {stats['records']}, host->device: {stats['out_records']}, "
          f"duration: {stats['seconds']} s", file=sys.stderr)
    print(f"found: {stats['cc']} CC, {stats['sysex']} sysEx, "
          f"{stats['program']} program change", file=sys.stderr)

    text = json.dumps(prof, ensure_ascii=False, indent=2) + "\n"
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"profile: {args.out}", file=sys.stderr)
        print("next: rename parameters, then test with "
              f"yrg-control set --profile {args.out} --param <id> --value <v>",
              file=sys.stderr)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
