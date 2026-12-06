#!/usr/bin/env python3
"""Place the functions of ours that discover.py could not find byte for byte, by what they refer to.

    fuzzy.py [--rounds 6] [--min-score 0.5]

For each function of ours (build/exact/b95/obj, CW 8.3) that has no b95 address yet, the targets
of its relocations that already have one (functions and data, through found.txt, refs.txt,
manual.txt and earlier rounds) form a multiset; each b95 function nobody claims gives the same
from its code (call/jmp rel32 targets, relocated dwords). The best-scoring b95 function
(Jaccard over the multisets, the sizes within a factor of 2) is taken when it scores at least
--min-score, beats the runner-up clearly, and the choice is mutual. Each round's placements add
targets for the next.

Writes fuzzy.txt (`name = 0xADDR; // score size ours/theirs`).
"""

import argparse
import collections
import csv
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from coff import Object  # noqa: E402
from match import c_name, functions_of, load_symbols  # noqa: E402
from pe import PE  # noqa: E402

EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
OBJ = os.path.join(REPO, "build", "exact", "b95", "obj")
FUNCS = os.path.join(REPO, "config", "PS2_3_0_1b95", "native", "functions.csv")


def load(p):
    return load_symbols(p) if os.path.exists(p) else {}


def our_functions(units_by_obj):
    out = []  # (key, size, [target keys])
    for f in sorted(os.listdir(OBJ)):
        if not f.endswith(".obj"):
            continue
        o = Object(os.path.join(OBJ, f))
        un = units_by_obj.get(f, f)
        for s, sec, start, end in functions_of(o):
            sc = o.section(sec)
            key = f"{un}/{c_name(s.name)}" if s.cls == 3 else c_name(s.name)
            tg = []
            for off, si, typ in sc.relocs:
                if start <= off < end:
                    t = o.symbols[si]
                    if t.name.startswith((".", "$", "@", "??_C")) or (
                        t.defined and t.value == 0 and o.section(t.section).name == t.name
                    ):
                        continue
                    tn = c_name(t.name)
                    tg.append(f"{un}/{tn}" if t.cls == 3 else tn)
            out.append((key, end - start, tg))
    return out


def their_functions():
    pe = PE(EXE)
    rel = set(pe.relocations())
    rows = [(int(r["start"], 16), int(r["size"])) for r in csv.DictReader(open(FUNCS))]
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = {}
    for a, n in rows:
        code = pe.read(a, n)
        tg = []
        for r in range(a, a + n - 3):
            if r in rel:
                tg.append(struct.unpack_from("<I", code, r - a)[0])
        for ins in md.disasm(code, a):
            if ins.mnemonic in ("call", "jmp") and ins.size == 5 and code[ins.address - a] in (0xE8, 0xE9):
                t = ins.address + 5 + struct.unpack_from("<i", code, ins.address - a + 1)[0]
                if not (a <= t < a + n):
                    tg.append(t)
        out[a] = (n, tg)
    return out


def jaccard(a, b):
    ca, cb = collections.Counter(a), collections.Counter(b)
    inter = sum((ca & cb).values())
    union = sum((ca | cb).values())
    return inter / union if union else 0.0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rounds", type=int, default=6)
    ap.add_argument("--min-score", type=float, default=0.5)
    a = ap.parse_args()
    import json

    units = json.load(open(os.path.join(REPO, "config", "PS2_3_0_1b95", "native", "exact_units.json")))
    units_by_obj = {u["path"].replace("/", "_") + ".obj": u.get("unit", os.path.basename(u["path"])) for u in units}
    placed = {**load(os.path.join(HERE, "refs.txt")), **load(os.path.join(HERE, "found.txt"))}
    placed.update(load(os.path.join(HERE, "tables.txt")))
    placed.update(load(os.path.join(HERE, "manual.txt")))
    mine = our_functions(units_by_obj)
    theirs = their_functions()
    fuzzy = {}
    for rnd in range(a.rounds):
        taken = set(placed.values())
        free = {ad: v for ad, v in theirs.items() if ad not in taken}
        # each free function's targets that are known addresses
        known = set(placed.values())
        tsets = {ad: [t for t in tg if t in known] for ad, (n, tg) in free.items()}
        inv = collections.defaultdict(set)
        for ad, ts in tsets.items():
            for t in set(ts):
                inv[t].add(ad)
        best_of_ours = {}
        for key, size, tg in mine:
            if key in placed:
                continue
            ts = [placed[t] for t in tg if t in placed]
            if len(ts) < 2:
                continue
            cands = set()
            for t in set(ts):
                cands |= inv.get(t, set())
            scored = []
            for c in cands:
                n = free[c][0]
                if not (size / 2 <= n <= size * 2):
                    continue
                scored.append((jaccard(ts, tsets[c]), c))
            scored.sort(reverse=True)
            if not scored or scored[0][0] < a.min_score:
                continue
            if len(scored) > 1 and scored[1][0] >= scored[0][0] - 0.15:
                continue
            best_of_ours[key] = (scored[0][1], scored[0][0], size)
        # mutual: the b95 function's best claimant is this one
        claim = collections.defaultdict(list)
        for key, (c, sc, size) in best_of_ours.items():
            claim[c].append((sc, key, size))
        new = 0
        for c, lst in claim.items():
            lst.sort(reverse=True)
            if len(lst) > 1 and lst[1][0] >= lst[0][0] - 0.15:
                continue
            sc, key, size = lst[0]
            placed[key] = c
            fuzzy[key] = (c, sc, size, free[c][0])
            new += 1
        print(f"round {rnd + 1}: {new} placed ({len(fuzzy)} in all)", flush=True)
        if not new:
            break
    with open(os.path.join(HERE, "fuzzy.txt"), "w") as f:
        f.write("// b95 addresses of our functions placed by what they refer to (fuzzy.py)\n")
        for k, (c, sc, s1, s2) in sorted(fuzzy.items(), key=lambda x: x[1][0]):
            f.write(f"{k} = 0x{c:08X}; // {sc:.2f} {s1}/{s2}\n")


if __name__ == "__main__":
    main()
