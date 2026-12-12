import re, sys, json

LINE = re.compile(r'^\s*([0-9a-f]+)\s+(\d+)\s+([CS])\s+([A-Za-z]{2}):(\d+):(\d+):(\d+)\s+(-?\d+)\s+(\d+)(?:\s*=\s*(.*))?$')

def packets(path, dev=4):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        m = LINE.match(line)
        if not m:
            continue
        _, ts, ev, kind, bus, dnum, ep, status, length, data = m.groups()
        if int(dnum) != dev or not data:
            continue
        raw = b""
        for tok in data.split():
            if len(tok) == 8:
                raw += bytes.fromhex(tok)
            else:
                raw += bytes([int(tok, 16)])
        if len(raw) % 4:
            continue
        direction = "out" if kind.lower().endswith("o") else "in"
        for i in range(0, len(raw), 4):
            pkt = raw[i:i+4]
            out.append((int(ts), direction, ep, pkt))
    return out

def sysex_stream(events):
    msgs = []
    cur = None
    start = None
    for ts, direction, ep, pkt in events:
        cin = pkt[0] & 0x0F
        if cin == 0x4:
            if cur is None:
                cur, start = bytearray(), ts
            cur.extend(pkt[1:4])
        elif cin in (0x5, 0x6, 0x7):
            n = {0x5: 1, 0x6: 2, 0x7: 3}[cin]
            if cur is None:
                cur, start = bytearray(), ts
            cur.extend(pkt[1:1+n])
            msgs.append((start, direction, bytes(cur)))
            cur = None
        elif cin == 0x3:
            msgs.append((ts, direction, bytes(pkt[1:4])))
        elif cin in (0x8, 0x9, 0xA, 0xB, 0xC, 0xD, 0xE):
            n = 2 if cin in (0xC, 0xD) else 3
            msgs.append((ts, direction, bytes(pkt[1:1+n])))
    return msgs

def fmt(b):
    return " ".join(f"{x:02X}" for x in b)

if __name__ == "__main__":
    path = sys.argv[1]
    msgs = sysex_stream(packets(path))
    print(f"сообщений: {len(msgs)}")
    for ts, d, m in msgs:
        print(f"{ts/1e6:12.6f} {d:>3} {fmt(m)}")
