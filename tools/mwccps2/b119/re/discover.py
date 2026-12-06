#!/usr/bin/env python3
"""Place our functions that do not match b119 where their bytes occur in the original.

    discover.py [--min 16] [--apply]

b95/re/discover.py for b119, on the objects exact.py b119 compiled (build/exact/b119/obj, CW 9.2):
each function of ours that build/exact/b119/match.csv does not list as `match` (compared at
another address, or not at all because the map has no name for it), of at least --min bytes, whose
bytes (relocation slots masked, trailing padding cut) occur exactly once in b119's .text, at the
start of a function of config/PS2_3_0_1b119/native/functions.csv where nothing of ours matches yet,
is placed there. Prints `name = 0xADDR;` lines; --apply writes them into symbols.txt (replacing
the name's old line). exact.py then checks the relocations, and relocnames.py names their targets.
"""

import argparse
import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "b95", "re"))
from coff import Object  # noqa: E402
from discover import find, strip_pad, text_of  # noqa: E402
from match import c_name, functions_of  # noqa: E402

MAP = os.path.join(REPO, "config", "PS2_3_0_1b119", "native")
OUT = os.path.join(REPO, "build", "exact", "b119")
EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b119", "mwccps2.exe")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--min", type=int, default=16)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    rows = list(csv.DictReader(open(os.path.join(OUT, "match.csv"))))
    matched = {r["name"] for r in rows if r["status"] == "match"}
    busy = {int(r["address"], 16) for r in rows if r["status"] == "match"}
    starts = {int(r["start"], 16) for r in csv.DictReader(open(os.path.join(MAP, "functions.csv")))}
    pe, tstart, text = text_of(EXE)
    units = json.load(open(os.path.join(MAP, "exact_units.json")))
    unit_of = {u["path"].replace("/", "_") + ".obj": os.path.basename(u["path"]) for u in units}
    hits_of = {}
    for f in sorted(os.listdir(os.path.join(OUT, "obj"))):
        if not f.endswith(".obj"):
            continue
        o = Object(os.path.join(OUT, "obj", f))
        un = unit_of.get(f, f.split("_")[-1][: -len(".obj")])
        for s, sec, start, end in functions_of(o):
            name = c_name(s.name)
            key = f"{un}/{name}" if s.cls == 3 else name
            if key in matched or name in matched:
                continue
            sc = o.section(sec)
            data = sc.data[start:end]
            masked = set()
            for off, _, _ in sc.relocs:
                if start <= off < end:
                    masked.update(range(off - start, off - start + 4))
            n = strip_pad(data, masked)
            if n < a.min:
                continue
            hits = [tstart + h for h in find(text, tstart, data[:n], masked)]
            if len(hits) == 1 and hits[0] in starts and hits[0] not in busy:
                hits_of.setdefault(hits[0], []).append(key)
    found = {ks[0]: ad for ad, ks in hits_of.items() if len(ks) == 1}
    for k, ad in sorted(found.items(), key=lambda x: x[1]):
        print(f"{k} = 0x{ad:08X}; // discover.py")
    print(f"{len(found)} functions placed", file=sys.stderr)
    if a.apply and found:
        p = os.path.join(MAP, "symbols.txt")
        lines = open(p).read().rstrip("\n").split("\n")
        keep = [ln for ln in lines if not (m := re.match(r"([^\s=]+)\s*=", ln)) or m.group(1) not in found]
        keep += [f"{k} = 0x{ad:08X}; // discover.py" for k, ad in sorted(found.items(), key=lambda x: x[1])]
        open(p, "w").write("\n".join(keep) + "\n")


if __name__ == "__main__":
    main()
