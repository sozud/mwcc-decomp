#!/usr/bin/env python3
"""2.3.3's opcode numbers against ours, as the ranges include/psp/BE.h's OP233(n) is written from.

    gen_op233.py

Pairs 2.3.3's table (re/gen_opmap233.py reads its initializer, 0x48A600) with OpcodeTablePS2.c:
by (name, format, n-th occurrence) first, then by name alone (2.3.3's trap-immediate and VU
mnemonics have other format strings). Prints the unpaired entries on both sides and our opcode
range by range: the difference 2.3.3's number makes, or `-` where we define nothing. Our
trap-immediate opcodes (teqi 0x2D, tgei 0x2F, tgeiu 0x30, tnei 0x37) sit where 2.3.3 has teq, tge,
tgeu and tne, and keep their numbers.
"""

import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "mwccpsp"))
import gen_opmap233 as g  # noqa: E402
from pe import PE  # noqa: E402


def main():
    t233, t = g.table233(PE(g.EXE)), g.ours()
    key = collections.defaultdict(list)
    for op in sorted(t233):
        key[t233[op][:2]].append(op)
    seen, pair = collections.Counter(), {}
    for op in sorted(t):
        n = seen[t[op]]
        seen[t[op]] += 1
        if n < len(key[t[op]]):
            pair[op] = key[t[op]][n]
    byname = collections.defaultdict(list)
    for op in sorted(t233):
        if op not in set(pair.values()):
            byname[t233[op][0]].append(op)
    for op in sorted(t):
        if op not in pair and byname.get(t[op][0]):
            pair[op] = byname[t[op][0]].pop(0)
    for op in (0x2D, 0x2F, 0x30, 0x37):
        pair.setdefault(op, op)
    used = set(pair.values())
    print("ours unpaired:", " ".join(f"{o:#x}:{t[o][0]}" for o in sorted(t) if o not in pair))
    print("2.3.3 unpaired:", " ".join(f"{o:#x}:{t233[o][0]}" for o in sorted(t233) if o not in used))
    full = [pair.get(i) for i in range(0x4AF)]
    i = 0
    while i < len(full):
        j = i
        if full[i] is None:
            while j < len(full) and full[j] is None:
                j += 1
            print(f"{i:#05x}..{j - 1:#05x}  -")
        else:
            d = full[i] - i
            while j < len(full) and full[j] is not None and full[j] - j == d:
                j += 1
            print(f"{i:#05x}..{j - 1:#05x}  {d:+#x}")
        i = j


if __name__ == "__main__":
    main()
