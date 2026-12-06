#!/usr/bin/env python3
"""Name b119 addresses from the relocations of functions whose bytes already match.

    relocnames.py [--apply]

Every function of build/exact/b119/match.csv (exact.py b119) that fails only with
`reloc:unknown NAME` has the original's bytes, so each of its relocation slots holds where the
original's target is: a DIR32 slot target+addend, a REL32 slot the displacement to it. Each name
the b119 map (config/PS2_3_0_1b119/native/symbols.txt) does not resolve gets the address its slots
agree on (all of them; a name the slots place differently is left out), unless that address
already has a name. Prints `name = 0xADDR;` lines; --apply appends them to symbols.txt.
"""

import argparse
import collections
import csv
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
import ps2_map  # noqa: E402
from coff import REL_DIR32, Object  # noqa: E402
from match import Resolver, c_name, functions_of, load_symbols  # noqa: E402
from pe import PE  # noqa: E402

MAP = os.path.join(REPO, "config", "PS2_3_0_1b119", "native")
OUT = os.path.join(REPO, "build", "exact", "b119")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    symbols = load_symbols(os.path.join(MAP, "symbols.txt"))
    _, amap = ps2_map.ps2_address_map(MAP)
    res = Resolver(r"_([0-9A-Fa-f]{8})$", amap)
    pe = PE(os.path.join(REPO, "orig", "PS2_3_0_1_b119", "mwccps2.exe"))
    units = json.load(open(os.path.join(MAP, "exact_units.json")))
    unit_of = {u["path"].replace("/", "_") + ".obj": os.path.basename(u["path"]) for u in units}
    votes = collections.defaultdict(collections.Counter)
    for r in csv.DictReader(open(os.path.join(OUT, "match.csv"))):
        if not r["status"].startswith("reloc:unknown"):
            continue
        o = Object(os.path.join(OUT, "obj", r["object"]))
        unit = r["name"].split("/")[0] if "/" in r["name"] else None
        want = r["name"].split("/")[-1]
        addr = int(r["address"], 16)
        for s, sec, start, end in functions_of(o):
            if c_name(s.name) != want:
                continue
            sc = o.section(sec)
            seg = pe.read(addr, end - start)
            for off, si, typ in sc.relocs:
                if not start <= off < end:
                    continue
                t = o.symbols[si]
                if t.name.startswith((".", "$", "@", "??_C")) or (
                    t.defined and t.value == 0 and o.section(t.section).name == t.name
                ):
                    continue
                name = c_name(t.name)
                own = t.cls == 3 or t.defined
                u = unit or unit_of.get(r["object"], r["object"].split("_")[-1][: -len(".obj")])
                target = symbols.get(f"{u}/{name}") if own else None
                if target is None:
                    target = res.original_address(name, symbols, u if own else None)
                if target is not None:
                    continue
                o_ = off - start
                addend = struct.unpack_from("<i", sc.data, off)[0]
                slot = struct.unpack_from("<I", seg, o_)[0]
                if typ == REL_DIR32:
                    v = (slot - addend) & 0xFFFFFFFF
                else:
                    v = (addr + o_ + 4 + struct.unpack_from("<i", seg, o_)[0] - addend) & 0xFFFFFFFF
                key = f"{u}/{name}" if t.cls == 3 else name
                votes[key][v] += 1
            break
    taken = set(symbols.values())
    lines = []
    for k, c in sorted(votes.items()):
        if len(c) != 1:
            print(f"// {k}: slots disagree {[hex(x) for x in c]}", file=sys.stderr)
            continue
        v = next(iter(c))
        # an alias of the same name (a static the map names Unit.c/name) or of a data_ADDR name is kept
        alias = any(
            x == v and (n.split("/")[-1] == k.split("/")[-1] or n.startswith("data_")) for n, x in symbols.items()
        )
        if v in taken and not alias:
            print(f"// {k}: {v:#x} already named", file=sys.stderr)
            continue
        taken.add(v)
        lines.append(f"{k} = 0x{v:08X}; // relocnames.py")
    print("\n".join(lines))
    if a.apply and lines:
        p = os.path.join(MAP, "symbols.txt")
        text = open(p).read()
        if not text.endswith("\n"):
            text += "\n"
        open(p, "w").write(text + "\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
