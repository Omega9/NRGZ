import sys
from parse_usbmidi import packets, sysex_stream, fmt

msgs = sysex_stream(packets("raw-bus1.bin", dev=4))
outs = [m for m in msgs if m[1] == "out"]
ins = [m for m in msgs if m[1] == "in"]
print(f"out={len(outs)} in={len(ins)}\n")

print("=== HOST -> DEVICE ===")
for ts, d, m in outs:
    print(f"{ts/1e6:12.6f}  {fmt(m)}")

print("\n=== DEVICE -> HOST ===")
for ts, d, m in ins:
    body = m[1:-2]
    chk = m[-2] if len(m) >= 2 else None
    calc = sum(body) & 0x7F
    mark = "ok" if chk == calc else f"BAD({chk:02X}!= {calc:02X})"
    print(f"{ts/1e6:12.6f}  {fmt(m)}   chk:{mark}")

print("\n=== pairing ===")
for i, (ts, d, m) in enumerate(outs):
    nxt = [x for x in ins if x[0] > ts][:1]
    resp = fmt(nxt[0][2]) if nxt else "-"
    print(f"{fmt(m)}\n   -> {resp}")
