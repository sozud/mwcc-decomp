#!/usr/bin/env python3
"""Attribute b137 functions without a source file to the back-end file next to them, by the call graph.

    attribute.py    list what it would attribute in best.csv (near.py applies it when it writes best.csv)

near.py labels b137's functions from assert strings and the functions of ours placed there, and fills
between two functions of the same file. What is left are runs of functions without asserts between two
files. The linker keeps each object's functions together and in order, so a run is the tail of the file
before it, the head of the file after it, or files with no assert at all.

Here, a run next to a back-end file (stream D of INVENTORY.md, a file named by an assert string) is cut
into the parts its own calls connect. A part belongs to the neighbouring file it shares a static link
with: it calls a function of that file that only that file and the part call, or one of its functions
is called only from that file. A part with static links to both neighbours, or to neither, stays
unattributed. The parts given to the file before the run must all precede those given to the file
after it; the functions between a part and its file go with it. Rounds repeat until nothing changes.
"""

import bisect
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "b95", "re"))
import capstone  # noqa: E402
from functions import PE  # noqa: E402

sys.path.insert(0, HERE)
from inventory import stream_of  # noqa: E402

EXE = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
# placed files of ours whose functions are near-verbatim in b137 (no assert string of their own)
ANCHORS = {"Liveness.c", "RegClasses.c"}


def calls_of(rows):
    """{start: [b137 functions it calls or takes the address of]}"""
    pe = PE(EXE)
    _, va, vsize, raw, _ = pe.section(".text")
    lo = pe.base + va
    starts = [s for s, _, _ in rows]
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = {}
    for s, n, _ in rows:
        code = pe.data[raw + s - lo : raw + s - lo + n]
        seen = []
        for ins in md.disasm(code, s):
            b = ins.bytes
            if b[0] in (0xE8, 0xE9) and len(b) == 5:
                t = ins.address + 5 + struct.unpack_from("<i", b, 1)[0]
            elif ins.mnemonic in ("push", "mov") and len(b) >= 5:
                t = struct.unpack_from("<I", b, len(b) - 4)[0]
            else:
                continue
            i = bisect.bisect_left(starts, t)
            if i < len(starts) and starts[i] == t and not s <= t < s + n:
                seen.append(t)
        out[s] = seen
    return out


def attribute(rows, unit_of, names=None):
    """{start: file} for the functions of rows ([(start, size, unit)]) that unit_of ({start: file or
    ''}) leaves without a file; names: the files assert strings name (default: every file in unit_of)."""
    names = set(names if names is not None else unit_of.values()) | ANCHORS
    calls = calls_of(rows)
    st = [s for s, _, _ in rows]
    pos = {a: i for i, a in enumerate(st)}
    callers = collections.defaultdict(set)
    for a, cs in calls.items():
        for c in cs:
            callers[c].add(a)
    unit = dict(unit_of)
    new = {}

    def backend(u):
        return bool(u) and u in names and stream_of(u) == "D ARM back end"

    def runs():
        i = 0
        while i < len(st):
            if unit[st[i]]:
                i += 1
                continue
            j = i
            while j < len(st) and not unit[st[j]]:
                j += 1
            yield i, j
            i = j

    changed = True
    while changed:
        changed = False
        for i, j in list(runs()):
            prev = unit[st[i - 1]] if i else ""
            nxt = unit[st[j]] if j < len(st) else ""
            if prev == nxt or not (backend(prev) or backend(nxt)):
                continue
            run = set(st[i:j])
            parent = {a: a for a in run}

            def find(a):
                while parent[a] != a:
                    parent[a] = parent[parent[a]]
                    a = parent[a]
                return a

            for a in run:
                for c in calls[a]:
                    if c in run:
                        parent[find(a)] = find(c)
            parts = collections.defaultdict(set)
            for a in run:
                parts[find(a)].add(a)
            assign = {}
            for part in parts.values():
                links = set()
                for a in part:
                    for c in calls[a]:
                        if c not in part and unit[c] in (prev, nxt):
                            if all(unit[b] == unit[c] or b in part for b in callers[c]):
                                links.add(unit[c])
                    cs = {unit[b] for b in callers[a] if b not in part}
                    if len(cs) == 1 and cs <= {prev, nxt}:
                        links |= cs
                links = {u for u in links if backend(u)}
                if len(links) == 1:
                    u = links.pop()
                    assign.update((a, u) for a in part)
            last_prev = max((a for a, u in assign.items() if u == prev), default=None)
            first_next = min((a for a, u in assign.items() if u == nxt), default=None)
            if last_prev is not None and first_next is not None and last_prev > first_next:
                continue
            for a, u in assign.items():
                for b in st[i : pos[a] + 1] if u == prev else st[pos[a] : j]:
                    if not unit[b]:
                        unit[b] = new[b] = u
                        changed = True
    return new


def main():
    import csv

    rows = [
        (int(r["start"], 16), int(r["size"]), r["unit"]) for r in csv.DictReader(open(os.path.join(HERE, "best.csv")))
    ]
    from near import table

    new = attribute(rows, {s: u for s, _, u in rows}, {u.rstrip("?") for _, _, u in table() if u})
    size = {s: n for s, n, _ in rows}
    for a, u in sorted(new.items()):
        print(f"{a:08x} {size[a]:6d} {u}")
    per = collections.Counter(new.values())
    print(f"{len(new)} functions ({sum(size[a] for a in new)} bytes) in {len(per)} files")


if __name__ == "__main__":
    main()
