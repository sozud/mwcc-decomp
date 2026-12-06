#!/usr/bin/env python3
"""How far each placed function of ours is from b119's: build/b119-status.csv and a per-unit summary.

    status.py [--unit SUBSTR] [--top N]

For every function of ours (build/exact/b119/obj, CW 8.3) with a b119 address in the map, its
instructions are compared with the original's (fn.py's relocation into b119's address space, so
operands that are addresses compare as names): `same` when the instruction streams are equal,
else the number of differing lines in a diff. Writes build/b119-status.csv
(unit,name,b119,size,status,ndiff) and prints, per unit, how many functions are the same, how many
differ and the differing ones with the fewest changed lines first (the cheapest to port).
"""

import argparse
import collections
import csv
import difflib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import fn  # noqa: E402
from coff import Object  # noqa: E402
from match import c_name, functions_of  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--unit")
    ap.add_argument("--top", type=int, default=8)
    a = ap.parse_args()
    b = fn.Build("b119")
    objdir = os.path.join(REPO, "build", "exact", "b119", "obj")
    units = json.load(open(os.path.join(REPO, "config", "PS2_3_0_1b119", "native", "exact_units.json")))
    unit_of = {u["path"].replace("/", "_") + ".obj": u["path"] for u in units}
    rows = []
    for f in sorted(os.listdir(objdir)):
        if not f.endswith(".obj") or (a.unit and a.unit not in unit_of.get(f, f)):
            continue
        o = Object(os.path.join(objdir, f))
        un = os.path.basename(unit_of.get(f, f))
        for s, sec, start, end in functions_of(o):
            name = c_name(s.name)
            key = f"{un}/{name}" if s.cls == 3 else name
            addr = b.syms.get(key) if s.cls == 3 else None
            addr = addr if addr is not None else b.syms.get(name)
            if addr is None or b.pe.off(addr - b.pe.base) is None:
                rows.append((unit_of.get(f, f), name, "", end - start, "unplaced", ""))
                continue
            st, size = b.extent(addr)
            theirs = fn.lines(b.pe.read(st, size), st, b.name)
            _, data, _ = fn.ours(name, objdir, b, st) if False else (None, None, None)
            # relocate ours from this object directly (fn.ours scans every object; this is faster)
            data = relocate(o, s, sec, start, end, un, b, st)
            mine = fn.lines(data, st, b.name)
            for side in (theirs, mine):
                while side and side[-1] in ("nop", "int3"):
                    side.pop()
            if theirs == mine:
                rows.append((unit_of.get(f, f), name, f"{st:08x}", end - start, "same", 0))
            else:
                nd = sum(
                    1
                    for l in difflib.unified_diff(theirs, mine, n=0, lineterm="")
                    if l[:1] in "+-" and l[:3] not in ("+++", "---")
                )
                rows.append((unit_of.get(f, f), name, f"{st:08x}", end - start, "differs", nd))
    out = os.path.join(REPO, "build", "b119-status.csv")
    with open(out, "w", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["unit", "name", "b119", "size", "status", "ndiff"])
        w.writerows(rows)
    by = collections.defaultdict(list)
    for r in rows:
        by[r[0]].append(r)
    tot = collections.Counter(r[4] for r in rows)
    for u in sorted(by):
        c = collections.Counter(r[4] for r in by[u])
        diff = sorted((r for r in by[u] if r[4] == "differs"), key=lambda r: r[5])
        print(
            f"{u}: same {c['same']}, differs {c['differs']}, unplaced {c['unplaced']}"
            + ("  | " + ", ".join(f"{r[1]}({r[5]})" for r in diff[: a.top]) if diff else "")
        )
    print(f"total: {dict(tot)} -> {out}")


def relocate(o, s, sec, start, end, unit, b, addr):
    import struct

    from coff import REL_DIR32

    sc = o.section(sec)
    data = bytearray(sc.data[start:end])
    unknown = 0
    for off, si, typ in sc.relocs:
        if not start <= off < end:
            continue
        t = o.symbols[si]
        tn = c_name(t.name)
        tgt = b.syms.get(f"{unit}/{tn}") if t.cls == 3 else None
        if tgt is None:
            tgt = b.syms.get(tn)
        if tgt is None and t.defined and o.section(t.section) is sc:
            tgt = addr + t.value - start
        o_ = off - start
        addend = struct.unpack_from("<i", data, o_)[0]
        if tgt is None:
            tgt = 0xEE0000 + unknown
            unknown += 1
        v = tgt + addend if typ == REL_DIR32 else tgt + addend - (addr + o_ + 4)
        struct.pack_into("<I", data, o_, v & 0xFFFFFFFF)
    return bytes(data)


if __name__ == "__main__":
    main()
