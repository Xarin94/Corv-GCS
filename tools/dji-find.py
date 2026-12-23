#!/usr/bin/env python3
"""Looks for an unknown value in a capture of the DJI bridge (capture_*.ndjson).

    tools/dji-find.py capture.ndjson             what there is: commands, lengths, rates
    tools/dji-find.py capture.ndjson --find zoom the fields that follow a value

For --find, change the value on the controller while the bridge app captures, and press its marker at
each step with the word and the number: "zoom 1", "zoom 2", "zoom 3", "zoom 5". Three different
numbers at least, about five seconds each. A field is listed when it stays still between two markers
and is everywhere the same multiple of the number (or its inverse: a focal length, an angle).

Nothing is sent anywhere. A capture holds your position and the serial numbers: keep it to yourself.
"""
import argparse
import collections
import json
import re
import struct
import sys

KINDS = [("u8", "<B"), ("u16", "<H"), ("i16", "<h"), ("u32", "<I"), ("f32", "<f"), ("f64", "<d")]
SETTLE_MS = 1200   # after a marker the value may still be moving


def read(path):
    frames, marks = [], []
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            try:
                o = json.loads(line)
            except ValueError:
                continue
            if o.get("kind") == "duml":
                frames.append((o["t"], (o["set"], o["id"], len(o["hex"]) // 2, o["snd"], o["type"] >> 7), bytes.fromhex(o["hex"])))
            elif o.get("kind") == "mark":
                marks.append((o["t"], str(o.get("label", ""))))
    return frames, marks


def listing(frames, marks):
    if not frames:
        return print("no DUML frames")
    seconds = max(1.0, (frames[-1][0] - frames[0][0]) / 1000)
    count = collections.Counter(key for _, key, _ in frames)
    print(f"{len(frames)} frames in {seconds:.0f} s, {len(marks)} markers\n\n command  sender  bytes   count     Hz")
    for (cs, ci, size, snd, reply), n in count.most_common():
        print(f"  {cs:02X}:{ci:02X}     {snd:02X}   {size:5d} {n:7d} {n / seconds:6.1f}{'  reply' if reply else ''}")


def find(frames, marks, word, tolerance):
    steps = []
    for i, (t, label) in enumerate(marks):
        # The app numbers its markers ("#3 zoom 2"): the number after the word
        m = re.search(re.escape(word) + r"\D*(\d+(?:[.,]\d+)?)", label, re.I)
        if m:
            end = marks[i + 1][0] if i + 1 < len(marks) else float("inf")
            steps.append((float(m.group(1).replace(",", ".")), t + SETTLE_MS, end))
    numbers = sorted({s[0] for s in steps})
    print(f"markers '{word}': {', '.join(f'{n:g}' for n in numbers) or 'none'}")
    if len(numbers) < 3 or min(numbers) <= 0:
        return print("three different numbers above zero are needed")
    seen = collections.defaultdict(lambda: [[] for _ in steps])
    for t, key, payload in frames:
        for i, (_, a, b) in enumerate(steps):
            if a <= t < b:
                seen[key][i].append(payload)
    hits = []
    for key, groups in seen.items():
        if not all(groups):
            continue
        for name, fmt in KINDS:
            width = struct.calcsize(fmt)
            for off in range(key[2] - width + 1):
                values = []
                for group in groups:
                    raw = {p[off:off + width] for p in group}
                    if len(raw) != 1:
                        break
                    values.append(struct.unpack(fmt, raw.pop())[0])
                if len(values) < len(steps) or not all(v == v and 1e-6 < abs(v) < 1e12 for v in values):
                    continue
                for law, ratios in (("x", [v / s[0] for v, s in zip(values, steps)]), ("1/", [v * s[0] for v, s in zip(values, steps)])):
                    if max(ratios) - min(ratios) <= tolerance * abs(ratios[0]):
                        hits.append((key, off, name, law, sum(ratios) / len(ratios), values))
    # The same bytes read wider, or with a sign, are the same field
    alone, width = [], {name: struct.calcsize(fmt) for name, fmt in KINDS}
    for h in sorted(hits, key=lambda h: (width[h[2]], h[1])):
        if not any(o[0] == h[0] and h[1] <= o[1] and o[1] + width[o[2]] <= h[1] + width[h[2]] for o in alone):
            alone.append(h)
    hits = alone
    if not hits:
        return print("no field follows it: it is not in this stream, or not as a plain number")
    print("\n command  byte  type  = number times")
    for (cs, ci, size, snd, _), off, name, law, ratio, values in sorted(hits, key=lambda h: (h[0], h[1])):
        print(f"  {cs:02X}:{ci:02X}   {off:5d}  {name:4s}  {'' if law == 'x' else '1/'}{ratio:g}"
              f"   ({size} B from {snd:02X}; read {', '.join(f'{v:g}' for v in values)})")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("capture")
    ap.add_argument("--find", metavar="WORD", help="the word of the markers: zoom, rpm...")
    ap.add_argument("--tolerance", type=float, default=0.03, help="how far from proportional, 0.03 = 3%%")
    args = ap.parse_args()
    frames, marks = read(args.capture)
    if args.find:
        find(frames, marks, args.find, args.tolerance)
    else:
        listing(frames, marks)


if __name__ == "__main__":
    sys.exit(main())
