#!/usr/bin/env python3
"""Write config/ARM_3_0_b<N>/ (the exact tool's and the native build's view of a neighbour of
mwccarm 3.0 build 137) by moving b137's map (config/ARM_3_0_b137) over to build N's exe.

    gen_config.py N [N ...]       (N: 131, 136, 138, 139; see builds.py)

The 3.0 builds around b137 were built with the same host from nearly the same sources (b<N>'s
.text is 0x610 bytes shorter than b137's, b136's and b138's sizes nearly equal), so b137's names
move to build N by aligning the two executables, as tools/mwccpsp/b210/re/align.py does for PSP:

1. functions: each function becomes its instructions (capstone) with the operands that move between
   builds masked (base-relocated slots, the displacements of calls and jumps that leave the
   function). The function lists are aligned (align.py's pair_functions) twice: first on the two
   exes' own tables (tools/mwccps2/b95/re/functions.py), where every start of b137's table
   (config/ARM_3_0_b137/functions.csv, with discover.py's starts beyond functions.py's) whose b<N>
   address the votes of step 2 give becomes a b<N> start too; then on b137's table against b<N>'s.
2. addresses: every pair of equal aligned instructions votes for what a relocated slot holds and
   where a call or jump goes, b137's against b<N>'s, and for its own address; a paired function
   votes for its start. .rdata and .data are aligned word by word (pointers masked) and vote too.
   Each b137 address takes the b<N> address most votes give it, when they outnumber the rest.
3. outputs (config/ARM_3_0_b<N>/):
   symbols.txt       every name of b137's symbols.txt whose address moves, and the sources'
                     b137_func_XXXXXXXX and b137_data_XXXXXXXX names b137's map lacks
   functions.csv     b<N>'s function table, with the paired b137 function's unit (else the
                     neighbours' when both agree, else b<N>'s own assert-string unit)
   addrmap.csv       PSP 219 -> b<N> (b137's PSP 219 -> b137, then b137 -> b<N>)
   exact_units.json  b137's units with -DMWCCARM_BUILD=N
   and tools/mwccarm/builds/b<N>/pairs.csv: b137 start, b<N> start, size in both, unit, name, and
   whether the masked code is the same (same/differs) or the function has no partner (b137/b<N> only).

Rerun after every b137 remap (config/ARM_3_0_b137 changes): b<N>'s map is regenerated from it.
"""

import argparse
import bisect
import collections
import csv
import functools
import importlib.util
import json
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
from match import load_symbols  # noqa: E402
from ps2_map import AddrMap  # noqa: E402

sys.path.insert(0, HERE)
import builds  # noqa: E402

_spec = importlib.util.spec_from_file_location(
    "align", os.path.join(REPO, "tools", "mwccpsp", "b210", "re", "align.py")
)
align = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(align)

EXE137 = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
SRC = os.path.join(REPO, "config", "ARM_3_0_b137")
FUNCTIONS_PY = os.path.join(REPO, "tools", "mwccps2", "b95", "re", "functions.py")


@functools.lru_cache(None)
def own_table(exe):
    """{start: assert-string unit} of functions.py over exe"""
    p = subprocess.run([sys.executable, FUNCTIONS_PY, exe], capture_output=True, text=True, check=True)
    return {int(r["start"], 16): r["unit"] for r in csv.DictReader(p.stdout.splitlines())}


def tokens(f):
    return [t for t, _ in f]


def insn_addrs(exe, i):
    """the addresses of function i's instructions, in the order Exe.insns lists them"""
    s, e = exe.starts[i], exe.end(i)
    return [ins.address for ins in align.CS.disasm(exe.text[s - exe.lo : e - exe.lo], s)]


def pair(a, b):
    """(function pairs, instruction-pair iterator inputs) of two Exe objects"""
    ia = [a.insns(i) for i in range(len(a.starts))]
    ib = [b.insns(i) for i in range(len(b.starts))]
    ha = [hash(tuple(tokens(f))) for f in ia]
    hb = [hash(tuple(tokens(f))) for f in ib]
    return align.pair_functions(ha, hb, ia, ib), ia, ib, ha, hb


def aligned_insns(a, b, fpairs, ia, ib):
    """(i, j, x, y): instruction x of a's function i equals instruction y of b's function j"""
    for i, j in fpairs:
        ta, tb = tokens(ia[i]), tokens(ib[j])
        for x, y in align.align_lists(ta, tb):
            if ta[x] == tb[y]:
                yield i, j, x, y


def code_votes(a, b, fpairs, ia, ib):
    """{b137 address: Counter of b<N> addresses}: a paired function's start, and in every pair of
    equal aligned instructions their own addresses, what their relocated slots hold and where
    their calls and jumps go"""
    votes = collections.defaultdict(collections.Counter)
    for i, j in fpairs:
        votes[a.starts[i]][b.starts[j]] += 2
    addr_a, addr_b = {}, {}
    for i, j, x, y in aligned_insns(a, b, fpairs, ia, ib):
        aa, ab = ia[i][x][1], ib[j][y][1]
        if len(aa) == len(ab):
            for p, q in zip(aa, ab):
                votes[p][q] += 1
        if i not in addr_a:
            addr_a[i] = insn_addrs(a, i)
        if j not in addr_b:
            addr_b[j] = insn_addrs(b, j)
        votes[addr_a[i][x]][addr_b[j][y]] += 1
    return votes


def best(votes):
    """{b137 address: the b<N> address most votes give it, when they outnumber the rest}"""
    out = {}
    for p, c in votes.items():
        (q, n), *rest = c.most_common()
        if n > sum(k for _, k in rest):
            out[p] = q
    return out


def source_addr_names():
    """the b137_func_XXXXXXXX and b137_data_XXXXXXXX names under src/ and include/"""
    pat = re.compile(rb"\bb137_(?:func|data)_[0-9A-F]{8}\b")
    out = set()
    for d in ("src", "include"):
        for root, _, fs in os.walk(os.path.join(REPO, d)):
            for f in fs:
                if f.endswith((".c", ".h", ".cpp", ".inc")):
                    out.update(m.decode() for m in pat.findall(open(os.path.join(root, f), "rb").read()))
    return out


def run(n):
    """write config/ARM_3_0_b<n> and tools/mwccarm/builds/b<n>/pairs.csv"""
    EXEN = os.path.join(REPO, "orig", builds.name(n), "mwccarm.exe")
    DST = os.path.join(REPO, "config", builds.name(n))
    OUT = os.path.join(HERE, f"b{n}")
    print(f"b{n}:")
    src_rows = list(csv.DictReader(open(os.path.join(SRC, "functions.csv"))))
    unit137 = {int(r["start"], 16): r["unit"] for r in src_rows}
    own137, ownN = own_table(EXE137), own_table(EXEN)

    # pass 1: the exes' own tables; every b137 start whose b<N> address the code's votes give
    # (aligned instructions, call targets, pointers) is a b<N> start too: b137's table has more
    # than functions.py finds (discover.py's), and so may b<N>
    a = align.Exe(EXE137, own137)
    b = align.Exe(EXEN, ownN)
    fpairs, ia, ib, _, _ = pair(a, b)
    first = best(code_votes(a, b, fpairs, ia, ib))
    moved = {first[s] for s in unit137 if s in first and b.lo <= first[s] < b.hi} - set(b.starts)
    startsN = set(b.starts) | moved
    print(f"functions: b137 {len(unit137)}, b{n} {len(b.starts)} and {len(moved)} more from b137's")

    # pass 2: b137's table against b<N>'s
    a = align.Exe(EXE137, unit137)
    b = align.Exe(EXEN, startsN)
    fpairs, ia, ib, ha, hb = pair(a, b)
    same = sum(1 for i, j in fpairs if ha[i] == hb[j])
    print(f"paired {len(fpairs)} functions ({same} with the same masked code)")
    votes = code_votes(a, b, fpairs, ia, ib)

    # data sections: words, pointers masked (their targets vote too)
    for name in (".rdata", ".data"):
        sa, sb = a.pe.section(name), b.pe.section(name)
        va_a, va_b = a.pe.base + sa[1], b.pe.base + sb[1]
        na, nb = min(sa[2], sa[4]) // 4, min(sb[2], sb[4]) // 4

        def words(exe, va, n):
            return [
                ("P",) if va + 4 * k in exe.relocs else ("W", struct.unpack("<I", exe.pe.read(va + 4 * k, 4))[0])
                for k in range(n)
            ]

        wa, wb = words(a, va_a, na), words(b, va_b, nb)
        for x, y in align.align_lists(wa, wb):
            if wa[x] != wb[y]:
                continue
            pa, pb = va_a + 4 * x, va_b + 4 * y
            votes[pa][pb] += 1
            if wa[x] == ("P",):
                votes[struct.unpack("<I", a.pe.read(pa, 4))[0]][struct.unpack("<I", b.pe.read(pb, 4))[0]] += 1

    amap = best(votes)
    keys = sorted(amap)

    def move(v):
        """b137 address -> b<N>: a voted address, else the delta of its neighbours when they agree
        (data that no instruction names, .bss among it)"""
        if v in amap:
            return amap[v]
        k = bisect.bisect_left(keys, v)
        lo = keys[k - 1] if k > 0 else None
        hi = keys[k] if k < len(keys) else None
        if lo is None or hi is None or v - lo > 0x400 or hi - v > 0x400:
            return None
        return v + amap[lo] - lo if amap[lo] - lo == amap[hi] - hi else None

    os.makedirs(DST, exist_ok=True)

    # b<N>'s function table
    paired = {b.starts[j]: a.starts[i] for i, j in fpairs}
    labels = [unit137.get(paired[s], "") if s in paired else None for s in b.starts]
    rows = []
    for k, s in enumerate(b.starts):
        u = labels[k]
        if u is None:
            prev = next((labels[m] for m in range(k - 1, -1, -1) if labels[m] is not None), "")
            nxt = next((labels[m] for m in range(k + 1, len(labels)) if labels[m] is not None), "")
            u = prev if prev == nxt else ownN.get(s, "")
        if not u:
            u = ownN.get(s, "")
        rows.append((s, b.end(k) - s, u))
    with open(os.path.join(DST, "functions.csv"), "w") as f:
        f.write("start,size,unit\n")
        for s, size, u in rows:
            f.write(f"{s:08x},{size},{u}\n")

    # names: b137's, and the b137_func_XXXXXXXX / b137_data_XXXXXXXX names the sources use for
    # b137 addresses b137's map has no name for (the native build resolves those by their address)
    names = load_symbols(os.path.join(SRC, "symbols.txt"))
    for k in sorted(source_addr_names() - set(names)):
        names[k] = int(k[-8:], 16)
    out, lost = {}, []
    for k, v in names.items():
        q = move(v)
        if q is None:
            lost.append(k)
        else:
            out[k] = q
    with open(os.path.join(DST, "symbols.txt"), "w") as f:
        f.write(f"// mwccarm 3.0 b{n} addresses of b137's names (config/ARM_3_0_b137/symbols.txt)\n")
        f.write(f"// moved by tools/mwccarm/builds/gen_config.py {n}: do not edit\n")
        for k, v in sorted(out.items(), key=lambda x: (x[1], x[0])):
            f.write(f"{k} = 0x{v:08X};\n")

    # PSP 219 -> b<N>
    psp = AddrMap(os.path.join(SRC, "addrmap.csv"))
    with open(os.path.join(DST, "addrmap.csv"), "w") as f:
        f.write("psp,ps2,votes,other\n")
        for p in psp.keys:
            q = move(psp.exact[p])
            if q is not None:
                f.write(f"{p:08x},{q:08x},1,0\n")

    units = json.load(open(os.path.join(SRC, "exact_units.json")))
    for u in units:
        u["args"] = [f"-DMWCCARM_BUILD={n}" if x == "-DMWCCARM_BUILD=137" else x for x in u["args"]]
    with open(os.path.join(DST, "exact_units.json"), "w") as f:
        json.dump(units, f, indent=1)
        f.write("\n")

    # pairs.csv: which b137 functions b<N> has the same, which differ
    byaddr = collections.defaultdict(list)
    for k, v in names.items():
        byaddr[v].append(k)
    size137 = {s: a.end(i) - s for i, s in enumerate(a.starts)}
    sizeN = {s: b.end(k) - s for k, s in enumerate(b.starts)}
    pa = {i: j for i, j in fpairs}
    pb = {j for _, j in fpairs}
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "pairs.csv"), "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["b137", "other", "size137", "size_other", "unit", "name", "how"])
        for i, s in enumerate(a.starts):
            nm = min(byaddr.get(s, [""]), key=len)
            if i in pa:
                j = pa[i]
                how = "same" if ha[i] == hb[j] else "differs"
                w.writerow([f"{s:08x}", f"{b.starts[j]:08x}", size137[s], sizeN[b.starts[j]], unit137[s], nm, how])
            else:
                w.writerow([f"{s:08x}", "", size137[s], "", unit137[s], nm, "b137 only"])
        for j, s in enumerate(b.starts):
            if j not in pb:
                w.writerow(["", f"{s:08x}", "", sizeN[s], rows[j][2], "", f"b{n} only"])

    named = {v for v in out.values()} & {s for s, _, _ in rows}
    print(
        f"symbols.txt: {len(out)} of {len(names)} names moved, {len(named)} of {len(rows)} functions named "
        f"({sum(z for s, z, _ in rows if s in named) // 1024} of {sum(z for _, z, _ in rows) // 1024} KB); "
        f"no b{n} address for {len(lost)}: {' '.join(sorted(lost)[:20])}"
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build", type=int, nargs="+", choices=builds.NEIGHBOURS)
    for n in ap.parse_args().build:
        run(n)


if __name__ == "__main__":
    main()
