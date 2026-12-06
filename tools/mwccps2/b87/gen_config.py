#!/usr/bin/env python3
"""Write config/PS2_3_0_1b87/native/ (the native build's and the exact tool's view of mwccps2
3.0.1 build 87) by aligning b87's mwccps2.exe with b95's.

    gen_config.py [--out DIR]

b87 (2003-12-08) is the build before b95 (2004-03-09), built the same way (CodeWarrior for
Windows 8.3, a 3.0 linker, the same section layout), so most functions are byte for byte the
same once the absolute addresses (the .reloc slots) and the displacements of calls and jumps
that leave a function are masked. b95's name map (config/PS2_3_0_1b95/native) is moved over
as b205's gen_config.py moves b198's:

1. every function of b95's function table (functions.csv) is searched in b87's .text with
   those bytes masked; a unique hit pairs it ("same"). The longest increasing chain of pairs is
   kept; between two chain links, functions with several hits take the one inside the gap, and
   when both builds have the same number of functions left in a gap (b87's starts:
   tools/mwccps2/b95/re/functions.py) they pair in order ("order": changed functions), else by
   instruction similarity ("similar").
2. the masked slots of "same" functions name further addresses: a .reloc slot's value in b95
   and in b87 (data, tables, functions), a call's target in both. A b95 address takes the b87
   address 80% of its slots agree on.
3. anything else: inside a "same" function at the same offset; in .rdata/.data by aligning the
   sections word by word (gen_config.py of b95: data_map); else the delta of the nearest known
   neighbours when they agree.

Outputs: symbols.txt, addrmap.csv (PSP -> b87 through b95's PSP -> b95 map), functions.csv
(b87's function table, units from the paired b95 functions), pairs.csv (b87 start and size,
b95 start, how), lost.txt (b95's names without a b87 address) and exact_units.json (b95's
units, with -DMWCCPS2_BUILD=87 and b87's opcode table).
"""

import argparse
import bisect
import csv
import difflib
import json
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
import importlib.util  # noqa: E402

import capstone  # noqa: E402
from match import load_symbols  # noqa: E402
from pe import PE  # noqa: E402

# b95's map generator: Image, data_map and lis
_spec = importlib.util.spec_from_file_location(
    "b95_gen_config", os.path.join(REPO, "tools", "mwccps2", "b95", "re", "gen_config.py")
)
b95gen = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(b95gen)

EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b87", "mwccps2.exe")
DST = os.path.join(REPO, "config", "PS2_3_0_1b87", "native")
SOURCES = {
    95: (
        os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe"),
        os.path.join(REPO, "config", "PS2_3_0_1b95", "native"),
    ),
}
WINDOW = 0x200


class Exe:
    def __init__(self, path):
        self.pe = pe = PE(path)
        raw = bytes(pe.data)
        _, va, vs, off, _ = pe.section(".text")
        self.lo, self.hi = pe.base + va, pe.base + va + vs
        self.text = raw[off : off + vs]
        self.relocs = sorted(pe.relocations())
        self.rel_set = set(self.relocs)

    def dword(self, a):
        return struct.unpack_from("<I", self.text, a - self.lo)[0]


CS = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def masked_bytes(x, start, size):
    """(bytes, masked offsets, [(offset, kind)]) of the function at start: kind "abs" for a
    .reloc slot, "rel" for the rel32 of a call/jmp/jcc leaving the function."""
    data = x.text[start - x.lo : start - x.lo + size]
    slots = []
    i = bisect.bisect_left(x.relocs, start)
    while i < len(x.relocs) and x.relocs[i] < start + size:
        slots.append((x.relocs[i] - start, "abs"))
        i += 1
    for ins in CS.disasm(data, start):
        b = ins.bytes
        if len(b) == 5 and b[0] in (0xE8, 0xE9) or len(b) == 6 and b[0] == 0x0F and 0x80 <= b[1] <= 0x8F:
            tgt = (ins.address + ins.size + struct.unpack_from("<i", b, ins.size - 4)[0]) & 0xFFFFFFFF
            if not start <= tgt < start + size:
                slots.append((ins.address - start + ins.size - 4, "rel"))
    masked = set()
    for o, _ in slots:
        masked.update(range(o, o + 4))
    end = len(data)
    while end > 0 and data[end - 1] in (0x90, 0xCC, 0x00) and end - 1 not in masked:
        end -= 1
    return data[:end], masked, [(o, k) for o, k in slots if o + 4 <= end]


def find(text, data, masked):
    """Every offset of text where data matches outside masked (the longest unmasked run as the
    anchor)."""
    best, i, n = (0, 0), 0, len(data)
    while i < n:
        if i in masked:
            i += 1
            continue
        j = i
        while j < n and j not in masked:
            j += 1
        if j - i > best[1] - best[0]:
            best = (i, j)
        i = j
    a0, a1 = best
    if a1 - a0 < 4:
        return None  # too little to tell
    anchor = data[a0:a1]
    hits = []
    p = text.find(anchor)
    while p >= 0 and len(hits) < 64:
        s = p - a0
        if s >= 0 and s + n <= len(text):
            seg = text[s : s + n]
            if all(seg[k] == data[k] for k in range(n) if k not in masked):
                hits.append(s)
        p = text.find(anchor, p + 1)
    return hits


def slot_target(x, start, off, kind):
    a = start + off
    if kind == "abs":
        return x.dword(a)
    return (a + 4 + struct.unpack_from("<i", x.text, a - x.lo)[0]) & 0xFFFFFFFF


HEX = re.compile(r"0x[0-9a-f]{5,}")


def insns(x, start, size):
    """[(key, address, size, [(offset in the instruction, kind)])] of the function at start: key is
    the mnemonic and operands with addresses blanked."""
    out = []
    data = x.text[start - x.lo : start - x.lo + size]
    for ins in CS.disasm(data, start):
        slots = [(r - ins.address, "abs") for r in range(ins.address, ins.address + ins.size - 3) if r in x.rel_set]
        b = ins.bytes
        if len(b) == 5 and b[0] in (0xE8, 0xE9) or len(b) == 6 and b[0] == 0x0F and 0x80 <= b[1] <= 0x8F:
            slots.append((ins.size - 4, "rel"))
        out.append(((ins.mnemonic, HEX.sub("A", ins.op_str)), ins.address, ins.size, slots))
    return out


def similar(a, b):
    return difflib.SequenceMatcher(None, [k for k, *_ in a], [k for k, *_ in b], autojunk=False)


def dst_function_starts():
    out = subprocess.run(
        [sys.executable, os.path.join(REPO, "tools", "mwccps2", "b95", "re", "functions.py"), EXE],
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    rows = list(csv.DictReader(out.splitlines()))
    return {int(r["start"], 16): r["unit"].rstrip("?") for r in rows}


def opcode_b87(n):
    """b95's opcode number in b87 (include/psp/BE.h: PS2_OP_B95), None for one b87 lacks"""
    if n < 0x125:
        return n
    if 0x14D <= n < 0x3E5:
        return n - 40
    if n >= 0x3F3:
        return n - 0x36
    return None


def registered(S, D, src, pair):
    """[(source function, b87 function)] from the peephole setup (func_005469C0), which registers
    (opcode, function) pairs with func_004AFD20: both builds register the same list."""
    sym = load_symbols(os.path.join(SOURCES[src][1], "symbols.txt"))
    setup, reg = sym["func_005469C0"], sym["func_004AFD20"]
    if setup not in pair or reg not in pair:
        return []

    funcs = csv.DictReader(open(os.path.join(SOURCES[src][1], "functions.csv")))
    size = next(int(r["size"]) for r in funcs if int(r["start"], 16) == setup) + 0x100

    def calls(x, start, reg):
        out, pushes = [], []
        for ins in CS.disasm(x.text[start - x.lo : start - x.lo + size], start):
            if ins.mnemonic == "push":
                pushes.append(ins.op_str)
            elif ins.mnemonic == "call":
                args = pushes[-2:]
                if ins.op_str == hex(reg) and len(args) == 2 and all(a.startswith("0x") for a in args):
                    out.append((int(args[1], 16), int(args[0], 16)))
                pushes = []
        return out

    a, b = calls(S, setup, reg), calls(D, pair[setup][0], pair[reg][0])
    if len(a) != len(b) or any(opcode_b87(oa) != ob for (oa, _), (ob, _) in zip(a, b)):
        print("  the peephole setups differ: no pairs from them")
        return []
    out = {}
    for (_, fa), (_, fb) in zip(a, b):
        if out.get(fa, fb) != fb:
            print(f"  peephole setup: {fa:#x} is registered as two b87 functions")
            return []
        out[fa] = fb
    print(f"  {len(out)} functions from the peephole setup")
    return sorted(out.items())


def move(src, D, dunits):
    """b{src}'s map moved to b87: a dict of what main writes."""
    src_exe, src_cfg = SOURCES[src]
    S = Exe(src_exe)
    sfun = [
        (int(r["start"], 16), int(r["size"]), r["unit"])
        for r in csv.DictReader(open(os.path.join(src_cfg, "functions.csv")))
    ]
    sstarts = [f[0] for f in sfun]
    sset = set(sstarts)

    # 1. functions by their masked bytes
    info, hits = {}, {}
    for st, size, _ in sfun:
        data, masked, slots = masked_bytes(S, st, size)
        info[st] = (data, masked, slots)
        h = find(D.text, data, masked) if len(data) >= 8 else None
        hits[st] = [D.lo + o for o in h] if h else []
    uniq = [(st, h[0]) for st, h in hits.items() if len(h) == 1]
    chain = b95gen.lis(uniq)
    pair = {s: (d, "same") for s, d in chain}
    # several hits: the one between the neighbouring chain links
    links = sorted(chain)
    lk = [s for s, _ in links]
    for st, h in hits.items():
        if st in pair or len(h) < 2:
            continue
        i = bisect.bisect_left(lk, st)
        lo_d = links[i - 1][1] if i > 0 else 0
        hi_d = links[i][1] if i < len(links) else 1 << 32
        inside = [d for d in h if lo_d < d < hi_d]
        if len(inside) == 1:
            pair[st] = (inside[0], "same")
    chain = b95gen.lis([(s, d) for s, (d, _) in pair.items()])
    pair = {s: pair[s] for s, _ in chain}
    nsame = len(pair)

    # 2. votes from the slots of same functions
    votes = {}
    for s, (d, how) in pair.items():
        if how != "same":
            continue
        for off, kind in info[s][2]:
            t1, t2 = slot_target(S, s, off, kind), slot_target(D, d, off, kind)
            votes.setdefault(t1, {}).setdefault(t2, 0)
            votes[t1][t2] += 1
    # a function the same functions call (or point at) where their slots agree is paired too
    sure_vote = {}
    for t1, v in votes.items():
        best, n = max(v.items(), key=lambda x: x[1])
        if n >= 0.8 * sum(v.values()):
            sure_vote[t1] = best
    called = [
        (st, sure_vote[st]) for st in sstarts if st not in pair and st in sure_vote and D.lo <= sure_vote[st] < D.hi
    ]
    chain = b95gen.lis([(s, d) for s, (d, _) in pair.items()] + called)
    pair = {s: pair.get(s, (d, "called")) for s, d in chain}

    # b87's function starts: functions.py's, every paired start, and what follows the end of a
    # same function (past its padding) when no start is known there
    ssz = {st: size for st, size, _ in sfun}
    dstarts = sorted(set(dunits) | {d for d, _ in pair.values()})
    more = set()
    for s, (d, how) in pair.items():
        if how != "same":
            continue
        e = d + ssz[s]
        while e < D.hi and D.text[e - D.lo] in (0x90, 0xCC):
            e += 1
        i = bisect.bisect_right(dstarts, d)
        if e < D.hi and (i == len(dstarts) or e < dstarts[i]):
            more.add(e)
    dstarts = sorted(set(dstarts) | more)
    # gaps with equal counts pair in order
    bounds = [(0, 0)] + sorted((s, d) for s, (d, _) in pair.items()) + [(1 << 32, 1 << 32)]
    eq = ne = 0
    unpaired = []
    for (s0, d0), (s1, d1) in zip(bounds, bounds[1:]):
        i0, i1 = bisect.bisect_right(sstarts, s0), bisect.bisect_left(sstarts, s1)
        j0, j1 = bisect.bisect_right(dstarts, d0), bisect.bisect_left(dstarts, d1)
        if i1 == i0:
            continue
        if i1 - i0 == j1 - j0:
            eq += 1
            for s, d in zip(sstarts[i0:i1], dstarts[j0:j1]):
                pair[s] = (d, "order")
        else:
            # unequal counts: pair by instruction similarity (best first, in order)
            ne += 1
            dend = lambda j: dstarts[j + 1] if j + 1 < len(dstarts) else D.hi  # noqa: E731
            cand = []
            for i in range(i0, i1):
                st = sstarts[i]
                a_ = insns(S, st, sfun[i][1])
                for j in range(j0, j1):
                    b_ = insns(D, dstarts[j], min(dend(j), d1) - dstarts[j])
                    if a_ and b_ and 0.5 < len(a_) / len(b_) < 2:
                        r = similar(a_, b_).ratio()
                        if r > 0.6:
                            cand.append((r, st, dstarts[j]))
            took = []
            for r, st, d in sorted(cand, reverse=True):
                if all((st < s2) == (d < d2) and st != s2 and d != d2 for s2, d2 in took):
                    took.append((st, d))
                    pair[st] = (d, "similar")
            unpaired += [x for x in sstarts[i0:i1] if x not in pair]
    # the peephole patterns: the functions the peephole setup registers, in the same order in
    # both, over what order and similarity paired
    table = registered(S, D, src, pair)
    taken = {d: s for s, (d, _) in pair.items()}
    for s, d in table:
        if s not in sset or pair.get(s, (0, ""))[1] == "same":
            continue
        if d in taken and taken[d] != s:
            del pair[taken[d]]
        pair[s] = (d, "table")
        taken[d] = s
    print(
        f"b{src} -> b87: {nsame}/{len(sfun)} functions the same, {len(pair) - nsame} paired otherwise "
        f"({eq} gaps), {len(unpaired)} unpaired ({ne} gaps of unequal counts)"
    )

    # b87 function table: the source's sizes where the function is the same, else to the next start
    # (functions.py's starts inside a function that is the same as a source function are not starts)
    ssize0 = {st: size for st, size, _ in sfun}
    spans = sorted((d, ssize0[s]) for s, (d, how) in pair.items() if how == "same")
    sp = [d for d, _ in spans]

    def inside_paired(x):
        i = bisect.bisect_right(sp, x) - 1
        return i >= 0 and spans[i][0] < x < spans[i][0] + spans[i][1]

    dtab = {}
    dall = sorted({d for d in dstarts if not inside_paired(d)} | {d for d, _ in pair.values()})
    for i, d in enumerate(dall):
        dtab[d] = (dall[i + 1] if i + 1 < len(dall) else D.hi) - d
    s_of = {d: s for s, (d, _) in pair.items()}
    ssize = {st: size for st, size, _ in sfun}
    sunit = {st: u for st, _, u in sfun}
    for d in list(dtab):
        s = s_of.get(d)
        if s is not None and pair[s][1] == "same":
            dtab[d] = ssize[s]

    # weaker: the slots of aligned instructions of functions that changed
    weak = {}
    for s, (d, how) in pair.items():
        if how == "same":
            continue
        a_ = insns(S, s, ssize[s])
        b_ = insns(D, d, dtab.get(d, ssize[s]))
        for i, j, n in similar(a_, b_).get_matching_blocks():
            for k in range(n):
                (_, sa, sz1, sl1), (_, da, sz2, sl2) = a_[i + k], b_[j + k]
                if sz1 != sz2 or [o for o, _ in sl1] != [o for o, _ in sl2]:
                    continue
                for o, kind in sl1:
                    t1 = slot_target(S, sa, o, kind)
                    t2 = slot_target(D, da, o, kind)
                    weak.setdefault(t1, {}).setdefault(t2, 0)
                    weak[t1][t2] += 1
    pts = {}
    for t1, v in votes.items():
        best, n = max(v.items(), key=lambda x: x[1])
        if n >= 0.8 * sum(v.values()):
            pts[t1] = best
    nweak = 0
    for t1, v in weak.items():
        if t1 in votes or t1 in sset:
            continue  # (a function start: only the pairing places it)
        best, n = max(v.items(), key=lambda x: x[1])
        if n >= 0.8 * sum(v.values()):
            pts[t1] = best
            nweak += 1
    print(f"  {len(pts)} addresses from the slots of same functions, {nweak} more from changed ones")
    for s, (d, how) in pair.items():
        if how in ("same", "called") or s not in pts:
            pts[s] = d
    keys = sorted(pts)
    # what the same functions say (names placed otherwise are weaker in main's merge)
    sure = {t for t in pts if t in votes} | {s for s, (_, how) in pair.items() if how in ("same", "called")}

    # 3. data sections aligned by content
    simg, dimg = b95gen.Image(src_exe), b95gen.Image(EXE)
    blocks = b95gen.data_map(simg, dimg, pts)
    bstarts = [b[0] for b in blocks]

    ssecs = [(S.pe.base + va, S.pe.base + va + vs, n) for n, va, vs, *_ in S.pe.sections]

    def section_of(x):
        return next((n for lo, hi, n in ssecs if lo <= x < hi), None)

    def to_dst(x):
        """(b87 address, 2 if sure else 1) or (None, 0)"""
        if x in pts:
            return pts[x], 2 if x in sure else 1
        if x in sset:
            return None, 0  # an unpaired function start
        if S.lo <= x < S.hi:
            fi = bisect.bisect_right(sstarts, x) - 1
            if fi >= 0 and x < sfun[fi][0] + sfun[fi][1]:
                fs = sfun[fi][0]
                if fs in pair and pair[fs][1] == "same":
                    return pair[fs][0] + (x - fs), 2
                return None, 0
        if simg.section(x):
            i = bisect.bisect_right(bstarts, x) - 1
            if i >= 0 and x < blocks[i][0] + blocks[i][2]:
                return blocks[i][1] + (x - blocks[i][0]), 2
            return None, 0
        i = bisect.bisect_left(keys, x)
        lo = keys[i - 1] if i > 0 else None
        hi = keys[i] if i < len(keys) else None
        sec = section_of(x)
        if sec and sec != ".text" and lo is not None and hi is not None:
            # data that is not initialised (.bss) moves as a block: the nearest known
            # neighbours of the same section on both sides agreeing on the delta place it
            if section_of(lo) == sec == section_of(hi) and pts[lo] - lo == pts[hi] - hi:
                return x + pts[lo] - lo, 1
        dl = pts[lo] - lo if lo is not None and x - lo <= WINDOW else None
        dh = pts[hi] - hi if hi is not None and hi - x <= WINDOW else None
        if dl is not None and dh is not None and dl == dh:
            return x + dl, 1
        if dl is not None and dh is None and hi is not None and x - lo <= WINDOW // 4:
            return x + dl, 1
        return None, 0

    sym = load_symbols(os.path.join(src_cfg, "symbols.txt"))
    names, conf = {}, {}
    for k, x in sym.items():
        y, c = to_dst(x)
        if y is not None:
            names[k], conf[k] = y, c
    rows = {}
    for r in csv.DictReader(open(os.path.join(src_cfg, "addrmap.csv"))):
        y, _ = to_dst(int(r["ps2"], 16))
        if y is not None:
            rows[int(r["psp"], 16)] = (y, r.get("votes", "1"), r.get("other", "0"))
    print(f"  symbols: {len(names)}/{len(sym)} moved; addrmap: {len(rows)} rows moved")
    return dict(
        spans=spans,
        dall=dall,
        src=src,
        sym=sym,
        names=names,
        conf=conf,
        rows=rows,
        dtab=dtab,
        s_of=s_of,
        pair=pair,
        sfun=sfun,
        sunit=sunit,
        cfg=src_cfg,
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default=DST)
    a = ap.parse_args()
    D = Exe(EXE)
    dunits = dst_function_starts()
    m = move(95, D, dunits)
    names = m["names"]
    lost = [k for k in sorted(m["sym"]) if k not in names]
    print(f"symbols: {len(names)}; {len(lost)} without a b87 address")
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "symbols.txt"), "w") as f:
        f.write("// PS2 3.0.1 b87 addresses of the names the sources use: b95's map moved to b87 by\n")
        f.write("// aligning the executables (tools/mwccps2/b87/gen_config.py)\n")
        for k, v in sorted(names.items(), key=lambda x: (x[1], x[0])):
            f.write(f"{k} = 0x{v:08X};\n")
    with open(os.path.join(a.out, "lost.txt"), "w") as f:
        f.write("// names of b95's map without a b87 address (gen_config.py)\n")
        for k in lost:
            f.write(f"{k}\n")
    with open(os.path.join(a.out, "addrmap.csv"), "w") as f:
        f.write("psp,ps2,votes,other\n")
        for p, (y, v, o) in sorted(m["rows"].items()):
            f.write(f"{p:08X},{y:08X},{v},{o}\n")
    print(f"addrmap: {len(m['rows'])} rows")

    # b87's function table: the pairing's starts, less those inside a function the same as one
    # of b95's (whose size it takes)
    spans = dict(m["spans"])
    sp = sorted(spans)
    starts = []
    for x in sorted(set(m["dall"])):
        i = bisect.bisect_left(sp, x) - 1
        if i >= 0 and sp[i] < x < sp[i] + spans[sp[i]]:
            continue
        starts.append(x)
    dtab = {}
    for i, x in enumerate(starts):
        dtab[x] = spans.get(x) or (starts[i + 1] if i + 1 < len(starts) else D.hi) - x
    with open(os.path.join(a.out, "functions.csv"), "w") as f:
        f.write("start,size,unit\n")
        for d in sorted(dtab):
            s = m["s_of"].get(d)
            u = m["sunit"].get(s) if s is not None else ""
            f.write(f"{d:08X},{dtab[d]},{u or dunits.get(d, '')}\n")
    with open(os.path.join(a.out, "pairs.csv"), "w") as f:
        f.write("b87,b87_size,b95,b95_how\n")
        for d in sorted(dtab):
            s = m["s_of"].get(d)
            cols = [f"{s:08X}", m["pair"][s][1]] if s is not None else ["", ""]
            f.write(f"{d:08X},{dtab[d]}," + ",".join(cols) + "\n")

    units = json.load(open(os.path.join(m["cfg"], "exact_units.json")))
    for u in units:
        u["args"] = ["-DMWCCPS2_BUILD=87" if x.startswith("-DMWCCPS2_BUILD=") else x for x in u["args"]]
        # b87's own opcode table (gen_opcode_table.py)
        u["path"] = u["path"].replace("OpcodeTablePS2B95.c", "OpcodeTablePS2B87.c")
    with open(os.path.join(a.out, "exact_units.json"), "w") as f:
        json.dump(units, f, indent=1)
        f.write("\n")
    print(f"wrote {a.out}")


if __name__ == "__main__":
    main()
