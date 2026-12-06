#!/usr/bin/env python3
"""Flag native storage that b95's map makes smaller than b119's.

    gapcheck.py [--ratio 0.5]

The native glue gives each original data object the room up to the next known address (twice
that, at least 2 KB). A name misplaced into the middle of a table shrinks the table's room and
the native then writes past it. For each glue bss/data name of the b95 build, compares that gap
with the same name's in b119 (build/PS2_3_0_1_b{95,119}/native/x86_64/glue) and lists the names
whose b95 gap is under --ratio of b119's, with the name that cuts it short.
"""

import argparse
import bisect
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))


def glue(build):
    d = os.path.join(REPO, "build", f"PS2_3_0_1_b{build}", "native", "x86_64", "glue")
    out = {}
    for f in ("bss.txt", "data.txt"):
        for line in open(os.path.join(d, f)):
            p = line.split()
            out[p[0]] = int(p[1], 16)
    return out


def known(build):
    cfg = "PS2_3_0_1b95" if build == 95 else "PS2_3_0_1b119"
    addrs = {}
    for line in open(os.path.join(REPO, "config", cfg, "native", "symbols.txt")):
        m = re.match(r"(\S+) = 0x([0-9A-F]+);", line)
        if m:
            addrs.setdefault(int(m.group(2), 16), m.group(1))
    return addrs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ratio", type=float, default=0.5)
    a = ap.parse_args()
    g95, g119 = glue(95), glue(119)
    k95, k119 = known(95), known(119)
    for g, k in ((g95, k95), (g119, k119)):
        for n, v in g.items():
            k.setdefault(v, n)
    s95, s119 = sorted(k95), sorted(k119)

    def gap(v, keys):
        i = bisect.bisect_right(keys, v)
        return (keys[i] - v) if i < len(keys) else 0x100, keys[i] if i < len(keys) else None

    for n, v in sorted(g95.items(), key=lambda x: x[1]):
        if n not in g119:
            continue
        a95, nxt = gap(v, s95)
        a119, _ = gap(g119[n], s119)
        if a119 > 0x400 and a95 < a.ratio * a119:
            print(f"{n}: b95 0x{v:08X} room 0x{a95:X}, b119 room 0x{a119:X}; cut by {k95.get(nxt)} at 0x{nxt:08X}")


if __name__ == "__main__":
    main()
