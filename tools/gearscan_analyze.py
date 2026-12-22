#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""PS5 Control Hub v0.27: find GTA VI's gearbox fields in a gearscan.bin recording.

gearscan.bin = records of a 40-byte header + 0x4000 bytes of the CVehicle the
player sat in, every 250 ms, plus what Control Hub sent (R2, L2, steering, the
wheel's H-shifter gear). This ranks offsets that behave like:
  gear      small integer (0..10) that steps by 1 now and then, several values
  throttle  float that follows R2        brake  float that follows L2
  steering  float that follows the stick rpm    float 0..1.2 that saw-tooths
Usage: python3 tools/gearscan_analyze.py gearscan.bin [--class 0a2df1d8] [--top 15]
"""
import argparse
import collections
import struct
import sys

HDR = struct.Struct("<IIQQIBBBBII")   # magic len t_ms veh cls r2 l2 lx gear page_bad seq
MAGIC = 0x31435347


def load(path):
    recs = []
    with open(path, "rb") as f:
        while True:
            h = f.read(HDR.size)
            if len(h) < HDR.size:
                break
            magic, ln, t, veh, cls, r2, l2, lx, gear, bad, seq = HDR.unpack(h)
            if magic != MAGIC:
                sys.exit("not a gearscan file (bad magic at record %d)" % len(recs))
            body = f.read(ln)
            if len(body) < ln:
                break
            recs.append(dict(t=t, veh=veh, cls=cls, r2=r2, l2=l2, lx=lx, gear=gear, bad=bad, body=body))
    return recs


def pearson(a, b):
    n = len(a)
    if n < 3:
        return 0.0
    ma, mb = sum(a) / n, sum(b) / n
    va = sum((x - ma) ** 2 for x in a)
    vb = sum((y - mb) ** 2 for y in b)
    if va <= 1e-12 or vb <= 1e-12:
        return 0.0
    return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / (va * vb) ** 0.5


def good_offsets(recs, size, width):
    bad = 0
    for r in recs:
        bad |= r["bad"]
    return [o for o in range(0, len(recs[0]["body"]) - size + 1, width) if not (bad >> (o // 4096)) & 1]


def gear_candidates(recs):
    out = []
    for fmt, size in (("<B", 1), ("<H", 2), ("<I", 4)):
        for o in good_offsets(recs, size, size):
            v = [struct.unpack_from(fmt, r["body"], o)[0] for r in recs]
            if max(v) > 10:
                continue
            distinct = set(v)
            if len(distinct) < 3:
                continue
            changes = [(a, b) for a, b in zip(v, v[1:]) if a != b]
            if len(changes) < 3 or len(changes) > len(v) * 0.4:
                continue                                  # a gear holds for a while
            steps = sum(1 for a, b in changes if abs(a - b) == 1)
            up_on_gas = sum(1 for i in range(1, len(v)) if v[i] == v[i - 1] + 1 and recs[i]["r2"] > 60)
            score = steps / len(changes) * 2 + min(len(distinct), 8) / 4 + up_on_gas / max(1, len(changes))
            out.append((score, o, size, sorted(distinct), len(changes), v))
    out.sort(reverse=True)
    return out


def float_cands(recs, signal, lo, hi):
    out = []
    for o in good_offsets(recs, 4, 4):
        v = [struct.unpack_from("<f", r["body"], o)[0] for r in recs]
        if any(x != x or x < lo or x > hi for x in v):    # NaN or out of range
            continue
        c = pearson(v, signal)
        if abs(c) > 0.5:
            out.append((abs(c), o, c, min(v), max(v)))
    out.sort(reverse=True)
    return out


def rpm_cands(recs):
    out = []
    for o in good_offsets(recs, 4, 4):
        v = [struct.unpack_from("<f", r["body"], o)[0] for r in recs]
        if any(x != x or x < 0.0 or x > 1.25 for x in v) or max(v) - min(v) < 0.3:
            continue
        drops = sum(1 for a, b in zip(v, v[1:]) if a - b > 0.15)   # falls at each upshift
        rises = sum(1 for a, b in zip(v, v[1:]) if 0 < b - a < 0.15)
        if drops >= 2 and rises > drops:
            out.append((drops + rises / 10, o, min(v), max(v), drops))
    out.sort(reverse=True)
    return out


def spark(v, n=60):
    step = max(1, len(v) // n)
    return " ".join(str(x) for x in v[::step][:n])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("--class", dest="cls")
    ap.add_argument("--top", type=int, default=12)
    a = ap.parse_args()
    recs = load(a.file)
    if not recs:
        sys.exit("no snapshots in the file")
    by = collections.Counter("%08x" % r["cls"] for r in recs)
    print("%d snapshots, %.0f s, vehicle classes: %s" % (len(recs), (recs[-1]["t"] - recs[0]["t"]) / 1000,
          ", ".join("%s x%d" % kv for kv in by.most_common())))
    cls = a.cls or by.most_common(1)[0][0]
    # one car at a time: same class and same object address (the longest run)
    runs = collections.Counter((r["cls"], r["veh"]) for r in recs if "%08x" % r["cls"] == cls)
    (c, veh), _ = runs.most_common(1)[0]
    recs = [r for r in recs if r["cls"] == c and r["veh"] == veh]
    print("analysing class %s at 0x%x: %d snapshots" % (cls, veh, len(recs)))
    hs = set(r["gear"] for r in recs)
    print("H-shifter gears seen by Control Hub: %s" % (sorted(hs) if hs != {0} else "none (no shifter, or not read)"))
    r2 = [r["r2"] / 255 for r in recs]
    l2 = [r["l2"] / 255 for r in recs]
    lx = [(r["lx"] - 128) / 128 for r in recs]

    print("\n== gear candidates (offset, size, values, changes) ==")
    for score, o, size, d, ch, v in gear_candidates(recs)[:a.top]:
        print("  0x%04x u%-2d score %.2f values %s changes %d" % (o, size * 8, score, d, ch))
        print("         %s" % spark(v))
    for name, sig, lo, hi in (("throttle (R2)", r2, -1.5, 1.5), ("brake (L2)", l2, -1.5, 1.5), ("steering (stick)", lx, -1.5, 1.5)):
        print("\n== %s ==" % name)
        if max(sig) - min(sig) < 0.05:
            print("  (input never moved in this recording)")
            continue
        for ac, o, cc, mn, mx in float_cands(recs, sig, lo, hi)[:a.top]:
            print("  0x%04x f32 corr %+.2f range %.2f..%.2f" % (o, cc, mn, mx))
    print("\n== rpm candidates (0..1.2, drop on upshift) ==")
    for sc, o, mn, mx, drops in rpm_cands(recs)[:a.top]:
        print("  0x%04x f32 range %.2f..%.2f drops %d" % (o, mn, mx, drops))


if __name__ == "__main__":
    main()
