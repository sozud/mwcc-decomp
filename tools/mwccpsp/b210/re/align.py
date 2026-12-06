#!/usr/bin/env python3
"""The name map of mwccpsp 3.0.1 build 210 (or another build older than 219), from 219's.

    align.py [--build 210|205|...]

210 and 219 were built with the same host (CodeWarrior for Windows 9.2) from nearly the same
sources (210's .text is 0x530 bytes shorter, .data the same size), so 219's names move to 210 by
aligning the two executables:

1. functions: 210's function table is recovered from the exe (tools/mwccps2/b95/re/functions.py);
   219's is config/PSP_3_0_1/functions.csv. Each function becomes a sequence of instructions
   (capstone) with the operands that move between builds masked: base-relocated slots and the
   displacements of relative branches. The two function lists are aligned (difflib): equal
   functions pair, and a run of differing functions pairs in order when both sides have as many
   (else each function with the most similar one left, when that is close enough).
2. addresses: in each pair of functions the instructions are aligned in turn, and every aligned
   instruction pair gives correspondences: what a relocated slot holds and where a call or jump
   goes, 219's against 210's. Each 219 address takes the 210 address most votes give it.
3. data that no instruction names: the .rdata/.data sections are aligned the same way, as words
   (pointers masked), and every aligned word gives its address.

Writes config/PSP_3_0_1b210/native/exact_units.json (219's units, the same host, with
-DMWCCPSP_BUILD=210), addrmap.csv (219 -> 210: psp,ps2,votes,other, the format
tools/mwccps2/ps2_map.py reads), functions.csv (210's starts, sizes and 219's unit labels) and
symbols.txt (every name of config/PSP_3_0_1/symbols{.manual,}.txt that moves, at its 210 address).

--build N does the same for build N (orig/PSP_3_0_1_bN, config/PSP_3_0_1bN/native); 205 was built
with the same host, and its .text is 0x6B0 bytes shorter than 219's.
"""

import argparse
import collections
import csv
import difflib
import json
import os
import re
import struct
import subprocess
import sys

import capstone

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
import match  # noqa: E402
from pe import PE  # noqa: E402
from ps2_map import AddrMap  # noqa: E402

EXE219 = os.path.join(REPO, "orig", "PSP_3_0_1", "mwccpsp.exe")
CFG219 = os.path.join(REPO, "config", "PSP_3_0_1")
BUILD = EXE210 = DST = None


def set_build(n):
    """the build to align with 219 (its original and its config directory)"""
    global BUILD, EXE210, DST
    BUILD = n
    EXE210 = os.path.join(REPO, "orig", f"PSP_3_0_1_b{n}", "mwccpsp.exe")
    DST = os.path.join(REPO, "config", f"PSP_3_0_1b{n}", "native")


set_build(210)
FUNCTIONS_PY = os.path.join(REPO, "tools", "mwccps2", "b95", "re", "functions.py")

CS = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
CS.detail = False
BRANCH = re.compile(r"^(call|jmp|j\w+|loop\w*)$")


class Exe:
    def __init__(self, path, starts):
        self.pe = PE(path)
        _, tva, tvs, traw, _ = self.pe.section(".text")
        self.lo = self.pe.base + tva
        self.hi = self.lo + tvs
        self.text = bytes(self.pe.data[traw : traw + tvs])
        self.relocs = self.pe.relocations()
        self.starts = sorted(s for s in starts if self.lo <= s < self.hi)

    def end(self, i):
        return self.starts[i + 1] if i + 1 < len(self.starts) else self.hi

    def insns(self, i):
        """[(token, [addresses it names])] of function i"""
        s, e = self.starts[i], self.end(i)
        out = []
        for ins in CS.disasm(self.text[s - self.lo : e - self.lo], s):
            b = bytearray(ins.bytes)
            addrs = []
            for k in range(len(b) - 3):
                if ins.address + k in self.relocs:
                    addrs.append(struct.unpack_from("<I", b, k)[0])
                    b[k : k + 4] = b"\0\0\0\0"
            if BRANCH.match(ins.mnemonic) and ins.op_str.startswith("0x"):
                t = int(ins.op_str, 16)
                if not s <= t < e:
                    addrs.append(t)
                # the displacement: the last 1 or 4 bytes
                n = 4 if len(b) >= 5 and ins.mnemonic in ("call", "jmp") or len(b) == 6 else 1
                tok = (ins.mnemonic, bytes(b[:-n]), t - s if s <= t < e else None)
            else:
                tok = (ins.mnemonic, bytes(b))
            out.append((tok, addrs))
        return out


def functions_210():
    p = subprocess.run([sys.executable, FUNCTIONS_PY, EXE210], capture_output=True, text=True, check=True)
    return [int(r["start"], 16) for r in csv.DictReader(p.stdout.splitlines())]


def load_symbols(path):
    """as exact.py reads them (tools/exact/match.py): a name given twice takes the later address"""
    return match.load_symbols(path)


def align_lists(a, b):
    """index pairs of a and b: equal items, and replace runs of equal length"""
    sm = difflib.SequenceMatcher(None, a, b, autojunk=False)
    pairs = []
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == "equal" or (op == "replace" and i2 - i1 == j2 - j1):
            pairs += zip(range(i1, i2), range(j1, j2))
    return pairs


def pair_functions(ha, hb, ia, ib):
    """align_lists over the functions, and in a run of differing functions with different counts
    on the two sides (a function inlined or split in one build) each function pairs, in order,
    with the most similar one left when its instructions are mostly the same"""
    sm = difflib.SequenceMatcher(None, ha, hb, autojunk=False)
    pairs = []
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == "equal" or (op == "replace" and i2 - i1 == j2 - j1):
            pairs += zip(range(i1, i2), range(j1, j2))
        elif op == "replace":
            j = j1
            for i in range(i1, i2):
                ta = [t for t, _ in ia[i]]
                best, bj = 0.6, None
                for k in range(j, j2):
                    r = difflib.SequenceMatcher(None, ta, [t for t, _ in ib[k]], autojunk=False).ratio()
                    if r > best:
                        best, bj = r, k
                if bj is not None:
                    pairs.append((i, bj))
                    j = bj + 1
    return pairs


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=int, default=210)
    set_build(ap.parse_args().build)
    f219 = [
        (int(r["start"], 16), int(r["size"]), r["unit"])
        for r in csv.DictReader(open(os.path.join(CFG219, "functions.csv")))
    ]
    unit219 = {s: u for s, _, u in f219}
    a = Exe(EXE219, [s for s, _, _ in f219])
    b = Exe(EXE210, functions_210())
    print(f"functions: 219 {len(a.starts)}, {BUILD} {len(b.starts)}")
    ia = [a.insns(i) for i in range(len(a.starts))]
    ib = [b.insns(i) for i in range(len(b.starts))]
    ha = [hash(tuple(t for t, _ in f)) for f in ia]
    hb = [hash(tuple(t for t, _ in f)) for f in ib]
    fpairs = pair_functions(ha, hb, ia, ib)
    same = sum(1 for i, j in fpairs if ha[i] == hb[j])
    print(f"paired {len(fpairs)} functions ({same} identical)")

    votes = collections.defaultdict(collections.Counter)
    for i, j in fpairs:
        votes[a.starts[i]][b.starts[j]] += 2
        ta, tb = [t for t, _ in ia[i]], [t for t, _ in ib[j]]
        for x, y in align_lists(ta, tb):
            if ta[x] != tb[y]:
                continue
            aa, ab = ia[i][x][1], ib[j][y][1]
            if len(aa) == len(ab):
                for p, q in zip(aa, ab):
                    votes[p][q] += 1

    # data sections: words, pointers masked (their targets vote too)
    for name in (".rdata", ".data"):
        sa, sb = a.pe.section(name), b.pe.section(name)
        va_a, va_b = a.pe.base + sa[1], b.pe.base + sb[1]
        na, nb = min(sa[2], sa[4]) // 4, min(sb[2], sb[4]) // 4

        def words(exe, va, n):
            out = []
            for k in range(n):
                v = va + 4 * k
                w = struct.unpack("<I", exe.pe.read(v, 4))[0]
                out.append(("P",) if v in exe.relocs else ("W", w))
            return out

        wa, wb = words(a, va_a, na), words(b, va_b, nb)
        for x, y in align_lists(wa, wb):
            if wa[x] != wb[y]:
                continue
            pa, pb = va_a + 4 * x, va_b + 4 * y
            votes[pa][pb] += 1
            if wa[x] == ("P",):
                votes[struct.unpack("<I", a.pe.read(pa, 4))[0]][struct.unpack("<I", b.pe.read(pb, 4))[0]] += 1

    # .bss: no contents; the code's references are all there is
    rows = []
    for p, c in sorted(votes.items()):
        (q, n), *rest = c.most_common()
        other = sum(k for _, k in rest)
        if n > other:
            rows.append((p, q, n, other))
    os.makedirs(DST, exist_ok=True)
    with open(os.path.join(DST, "addrmap.csv"), "w") as f:
        f.write("psp,ps2,votes,other\n")
        for p, q, n, o in rows:
            f.write(f"{p:08X},{q:08X},{n},{o}\n")
    print(f"addrmap: {len(rows)} 219 -> {BUILD} addresses")
    amap = AddrMap(os.path.join(DST, "addrmap.csv"))

    # 210's functions with 219's unit labels (a paired function's, else the nearest
    # labelled neighbours' when both agree)
    paired = {b.starts[j]: a.starts[i] for i, j in fpairs}
    labels = [unit219.get(paired.get(s), "") if s in paired else None for s in b.starts]
    with open(os.path.join(DST, "functions.csv"), "w") as f:
        f.write("start,size,unit\n")
        for k, s in enumerate(b.starts):
            u = labels[k]
            if u is None:
                prev = next((labels[m] for m in range(k - 1, -1, -1) if labels[m] is not None), "")
                nxt = next((labels[m] for m in range(k + 1, len(labels)) if labels[m] is not None), "")
                u = prev if prev == nxt else ""
            f.write(f"{s:08x},{b.end(k) - s},{u}\n")

    names = load_symbols(os.path.join(CFG219, "symbols.manual.txt"))
    for k, v in load_symbols(os.path.join(CFG219, "symbols.txt")).items():
        names.setdefault(k, v)
    moved, lost = {}, []
    for k, v in names.items():
        q = amap(v)
        if q is None:
            lost.append(k)
        else:
            moved[k] = q
    with open(os.path.join(DST, "symbols.txt"), "w") as f:
        f.write(f"// PSP 3.0.1 b{BUILD} addresses of 219's names (config/PSP_3_0_1/symbols{{.manual,}}.txt)\n")
        f.write("// moved by tools/mwccpsp/b210/re/align.py: do not edit\n")
        for k, v in sorted(moved.items(), key=lambda x: (x[1], x[0])):
            f.write(f"{k} = 0x{v:08X};\n")
    units = json.load(open(os.path.join(CFG219, "exact_units.json")))
    for u in units:
        k = u["args"].index("-DMWCCPSP=1")
        u["args"].insert(k + 1, f"-DMWCCPSP_BUILD={BUILD}")
    with open(os.path.join(DST, "exact_units.json"), "w") as f:
        f.write("[\n" + ",\n".join(json.dumps(u) for u in units) + "\n]\n")
    print(
        f"symbols: {len(moved)} of {len(names)} names moved; no {BUILD} address for {len(lost)}: {' '.join(sorted(lost)[:30])}"
    )


if __name__ == "__main__":
    main()
