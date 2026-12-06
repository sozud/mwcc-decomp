#!/usr/bin/env python3
"""Pair b137's functions with ours by the shape of their code, where the bytes differ.

    near.py [--min-score 0.6] [--k 6]

Our functions are discover.py's objects (build/arm137/re/<set>/obj, CW 9.2);
b137's are the function table (functions.py over orig/ARM_3_0_b137/mwccarm.exe, plus every start
discover.py placed). Each function becomes the set of its k-grams of x86 mnemonics (operands,
registers and addresses ignored), and every b137 function is scored against every function of
ours that shares a k-gram (Jaccard of the sets).

A b137 function is named after a function of ours when that one is its best candidate and it is
that one's best b137 function (mutual), scoring at least --min-score, clearly ahead of the
runner-up (0.1), and either in the same source file (b137's assert-string unit, functions.py) or
scoring at least 0.85. found.txt's placements stay as they are.

The runs left without a file next to a back-end file are attributed by the call graph (attribute.py).

Writes near.txt (`name = 0xADDR; // score unit ours/theirs bytes`) and best.csv: every b137
function's best candidate of ours (start,size,unit,score,name,our_unit), which the inventory
(inventory.py) reads to classify b137's files as verbatim, near-verbatim or new.
"""

import argparse
import bisect
import collections
import csv
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from coff import Object  # noqa: E402

sys.path.insert(0, HERE)
from attribute import attribute  # noqa: E402
from discover import SETS, load_units, text_of  # noqa: E402
from match import c_name, functions_of, load_symbols  # noqa: E402

EXE = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
OBJ = os.path.join(REPO, "build", "arm137", "re")
MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def table():
    """[(start, size, unit)] of b137: functions.py plus discover.py's starts."""
    out = subprocess.run(
        [sys.executable, os.path.join(REPO, "tools", "mwccps2", "b95", "re", "functions.py"), EXE],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    rows = {int(r["start"], 16): r["unit"] for r in csv.DictReader(out.splitlines())}
    found = os.path.join(HERE, "found.txt")
    for a in (load_symbols(found) if os.path.exists(found) else {}).values():
        rows.setdefault(a, "")
    pe, lo, text = text_of(EXE)
    hi = lo + len(text)
    # hand-placed names start functions too (functions.py merges runs of small ones)
    manual = os.path.join(HERE, "manual.txt")
    for a in (load_symbols(manual) if os.path.exists(manual) else {}).values():
        if lo <= a < hi:
            rows.setdefault(a, "")
    starts = sorted(rows)
    # functions.py takes a file name only after a NUL; b137 packs some (DWARF2.c, CodeGenExprs.c,
    # PCodeExpandThumb.c, DivideOpt.c, CIRStreamType.c) after other bytes: the assert pushes of
    # every such name label the functions functions.py left without a file
    data = open(EXE, "rb").read()
    for m in re.finditer(rb"(?<![A-Za-z_0-9.])([A-Za-z_][A-Za-z_0-9]*\.(?:c|cpp))\x00", data):
        va = next(
            (pe.base + v + m.start(1) - raw for _, v, _, raw, rs in pe.sections if raw <= m.start(1) < raw + rs), None
        )
        if va is None:
            continue
        for h in re.finditer(re.escape(b"\x68" + struct.pack("<I", va)), text):
            f = starts[bisect.bisect_right(starts, lo + h.start()) - 1]
            if not rows[f] or rows[f].endswith("?"):
                rows[f] = m.group(1).decode()
    cases = case_labels(pe, lo, text, data, starts)
    starts = [s for s in starts if s not in cases]
    return [(s, (starts[i + 1] if i + 1 < len(starts) else hi) - s, rows[s]) for i, s in enumerate(starts)]


def case_labels(pe, lo, text, data, starts):
    """The starts that are a switch's case labels: 16-aligned after a jmp, so functions.py takes
    them, but no call reaches them and a jump table of the function before them names them."""

    def word(va):
        for _, v, vs, raw, _ in pe.sections:
            if pe.base + v <= va < pe.base + v + vs - 3:
                return struct.unpack_from("<I", data, raw + va - pe.base - v)[0]
        return None

    calls = set()
    for m in re.finditer(rb"\xe8", text):
        if m.start() + 5 <= len(text):
            calls.add(lo + m.start() + 5 + struct.unpack_from("<i", text, m.start() + 1)[0])
    jumps = {}  # case label -> the jmp [reg*4 + table] instructions whose table names it
    for m in re.finditer(rb"\xff\x24[\x85\x8d\x95\x9d\xad\xb5\xbd]", text):
        j = lo + m.start()
        table = struct.unpack_from("<I", text, m.start() + 3)[0]
        k = 0
        while True:
            v = word(table + 4 * k)
            if v is None or not j - 0x4000 < v < j + 0x4000:
                break
            jumps.setdefault(v, set()).add(j)
            k += 1
    out = set()
    for i, s in enumerate(starts):
        if i and s in jumps and s not in calls and any(starts[i - 1] <= j < s for j in jumps[s]):
            out.add(s)
    return out


def mnemonics(code, addr=0):
    out = []
    for ins in MD.disasm(code, addr):
        out.append(ins.mnemonic)
    while out and out[-1] in ("nop", "int3"):
        out.pop()
    return out


def grams(m, k):
    if len(m) < k:
        return {tuple(m)} if m else set()
    return {tuple(m[i : i + k]) for i in range(len(m) - k + 1)}


def ours(k):
    """{key: (unit, size, grams)} of every function of ours, earlier sets first."""

    res = {}
    for s in SETS:
        if not os.path.exists(SETS[s]):
            continue
        for u in load_units(s):
            obj = os.path.join(OBJ, s, "obj", u["path"].replace("/", "_") + ".obj")
            if not os.path.isfile(obj):
                continue
            o = Object(obj)
            un = u.get("unit", os.path.basename(u["path"]))
            for sym, sec, start, end in functions_of(o):
                name = c_name(sym.name)
                key = f"{un}/{name}" if sym.cls == 3 else name
                if key in res:
                    continue
                m = mnemonics(o.section(sec).data[start:end])
                if len(m) >= 4:
                    res[key] = (un, end - start, grams(m, k))
    return res


def labels(rows, placed):
    """b137 start -> source file: the assert-string unit (functions.py), else the unit of ours
    placed there, then filled between two functions of the same file."""
    lab = {s: u.rstrip("?") for s, _, u in rows if u and not u.endswith("?")}
    for a, un in placed.values():
        if un:
            lab.setdefault(a, un)
    starts = [s for s, _, _ in rows]
    known = [i for i, s in enumerate(starts) if s in lab]
    out = dict(lab)
    for i, j in zip(known, known[1:]):
        if lab[starts[i]] == lab[starts[j]]:
            for k in range(i + 1, j):
                out[starts[k]] = lab[starts[i]]
    return {s: out.get(s, "") for s in starts}


def pair(best, cand_of, found, placed, ourf, unit_of, min_score):
    near = {}
    for start, scored in best.items():
        sc, key = scored[0]
        if start in placed or key in found:
            continue
        runner = scored[1][0] if len(scored) > 1 else 0.0
        if sc < min_score or sc - runner < 0.1:
            continue
        if max(cand_of[key])[1] != start:
            continue
        if ourf[key][0] != unit_of[start] and sc < 0.85:
            continue
        near[key] = (start, sc)
    return near


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--min-score", type=float, default=0.6)
    ap.add_argument("--k", type=int, default=6)
    a = ap.parse_args()
    _, lo, text = text_of(EXE)
    rows = table()
    found = load_symbols(os.path.join(HERE, "found.txt"))
    placed = set(found.values())
    ourf = ours(a.k)
    index = collections.defaultdict(list)
    for key, (_, _, g) in ourf.items():
        for x in g:
            index[x].append(key)
    best = {}  # b137 start -> [(score, key)] top 2
    cand_of = collections.defaultdict(list)  # our key -> [(score, start)]
    for start, size, unit in rows:
        g = grams(mnemonics(text[start - lo : start - lo + size], start), a.k)
        if not g:
            continue
        shared = collections.Counter()
        for x in g:
            for key in index.get(x, ()):
                shared[key] += 1
        scored = sorted(((n / (len(g) + len(ourf[key][2]) - n), key) for key, n in shared.items()), reverse=True)[:2]
        if scored:
            best[start] = scored
            for sc, key in scored[:1]:
                cand_of[key].append((sc, start))
    size_of = {s: n for s, n, _ in rows}
    near = {}
    for _ in range(3):
        unit_of = labels(
            rows,
            {
                **{k: (a, ourf[k][0] if k in ourf else "") for k, a in found.items()},
                **{k: (a, ourf[k][0]) for k, (a, _) in near.items()},
            },
        )
        near = pair(best, cand_of, found, placed, ourf, unit_of, a.min_score)
    unit_of = labels(
        rows,
        {
            **{k: (a, ourf[k][0] if k in ourf else "") for k, a in found.items()},
            **{k: (a, ourf[k][0]) for k, (a, _) in near.items()},
        },
    )
    unit_of.update(attribute(rows, unit_of, {u.rstrip("?") for _, _, u in rows if u}))
    with open(os.path.join(HERE, "near.txt"), "w") as f:
        f.write("// b137 addresses of our functions paired by the shape of their code (near.py)\n")
        for key, (start, sc) in sorted(near.items(), key=lambda x: x[1][0]):
            f.write(f"{key} = 0x{start:08X}; // {sc:.2f} {unit_of[start] or '-'} {ourf[key][1]}/{size_of[start]}\n")
    with open(os.path.join(HERE, "best.csv"), "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["start", "size", "unit", "score", "name", "our_unit"])
        for start, size, unit in rows:
            sc, key = best.get(start, [(0.0, "")])[0]
            w.writerow([f"{start:08x}", size, unit_of[start], f"{sc:.2f}", key, ourf[key][0] if key else ""])
    nb = sum(size_of[s] for s, _ in near.values())
    print(f"near: {len(near)} functions paired ({nb // 1024} KB)")


if __name__ == "__main__":
    main()
