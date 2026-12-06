#!/usr/bin/env python3
"""Recover a function list for mwccpsp.exe and guess each function's unit.

    functions.py bin/mwccpsp.exe > tools/mwccpsp/re/functions.csv

Function starts are the union of
  * targets of direct `call rel32` instructions,
  * 16-byte aligned .text addresses stored in data (function pointers; MW x86
    aligns functions to 16), except pointers in .exc and in switch tables.
Each function ends where the next one starts.

Units come from assertion call sites: `CError_Internal("File.c", line)` pushes
the address of the file-name string, so a function that references "File.c"
belongs to File.c. Unlabelled functions between two functions of the same
unit inherit it (translation units are contiguous in the link).
"""

import re
import struct
import sys
from bisect import bisect_right


class PE:
    def __init__(self, path):
        self.data = d = open(path, "rb").read()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        nsec = struct.unpack_from("<H", d, pe + 6)[0]
        opt = pe + 24
        self.base = struct.unpack_from("<I", d, opt + 28)[0]
        optsize = struct.unpack_from("<H", d, pe + 20)[0]
        self.dirs = [struct.unpack_from("<II", d, opt + 96 + 8 * i) for i in range(16)]
        self.sections = []
        for i in range(nsec):
            s = opt + optsize + 40 * i
            name = d[s : s + 8].rstrip(b"\0").decode()
            vsize, va, rsize, raw = struct.unpack_from("<IIII", d, s + 8)
            self.sections.append((name, va, vsize, raw, rsize))

    def section(self, name):
        return next(s for s in self.sections if s[0] == name)

    def off(self, rva):
        for _, va, vs, raw, rs in self.sections:
            if va <= rva < va + max(vs, rs):
                return rva - va + raw
        return None

    def relocs(self):
        rva, size = self.dirs[5]
        p, end = self.off(rva), self.off(rva) + size
        while p < end:
            page, blk = struct.unpack_from("<II", self.data, p)
            if blk == 0:
                break
            for i in range((blk - 8) // 2):
                e = struct.unpack_from("<H", self.data, p + 8 + 2 * i)[0]
                if e >> 12 == 3:  # HIGHLOW
                    yield page + (e & 0xFFF)
            p += blk


def main():
    pe = PE(sys.argv[1])
    d = pe.data
    _, tva, tvs, traw, _ = pe.section(".text")
    text = d[traw : traw + tvs]
    lo, hi = pe.base + tva, pe.base + tva + tvs

    starts = {lo}
    calls = {}
    for i in range(len(text) - 5):
        if text[i] == 0xE8:
            tgt = lo + i + 5 + struct.unpack_from("<i", text, i + 1)[0]
            if lo <= tgt < hi and (tgt - lo) % 16 == 0:
                calls[tgt] = calls.get(tgt, 0) + 1

    # a stray E8 byte inside an instruction can look like a call to a
    # 16-aligned address in the middle of a function; a real function start
    # follows padding or an instruction that ends a function (ret, jmp)
    def after_end(v):
        b = text[v - lo - 6 : v - lo]
        return b[-1] in (0x90, 0xCC, 0xC3) or b[-3] == 0xC2 or b[-5] == 0xE9 or b[-2] == 0xEB or b[0:2] == b"\xff\x25"

    calls = {v: n for v, n in calls.items() if after_end(v)}
    starts |= set(calls)
    # pointers stored in data. Skip .exc (exception ranges point mid-function)
    # and runs of >=3 consecutive pointers with targets close together
    # (switch jump tables, whose case labels are 16-aligned too).
    stored = {}
    for rva in pe.relocs():
        o = pe.off(rva)
        if o is None or tva <= rva < tva + tvs:
            continue
        sec = next((s[0] for s in pe.sections if s[1] <= rva < s[1] + max(s[2], s[4])), "")
        if sec == ".exc":
            continue
        v = struct.unpack_from("<I", d, o)[0]
        if lo <= v < hi:
            stored[rva] = v
    table = set()
    run = []
    for rva in sorted(stored) + [None]:
        if run and rva == run[-1] + 4:
            run.append(rva)
            continue
        if len(run) >= 3:
            # adjacent switch tables merge into one run; an entry belongs to
            # a table if a neighbouring entry points close to it
            vs = [stored[r] for r in run]
            for k, v in enumerate(vs):
                near = [vs[j] for j in (k - 1, k + 1) if 0 <= j < len(vs)]
                if any(abs(v - w) < 8192 for w in near):
                    table.add(v)
        run = [rva] if rva is not None else []

    def padded(v):  # function starts follow nop/int3 padding; case labels don't
        return text[v - lo - 1] in (0x90, 0xCC) if v > lo else True

    ptrs = {v for v in stored.values() if (v - lo) % 16 == 0 and (v not in table or v in calls or padded(v))}
    starts |= ptrs

    # the statically linked command-line parser and driver code is not
    # 16-aligned: take unaligned targets of real call instructions (found by
    # disassembling every function found so far) when they follow a function end
    try:
        import capstone
    except ImportError:
        capstone = None
    if capstone:
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        order = sorted(starts)
        for k, f in enumerate(order):
            end = order[k + 1] if k + 1 < len(order) else hi
            for ins in cs.disasm(text[f - lo : end - lo], f):
                if ins.mnemonic == "call" and ins.op_str.startswith("0x"):
                    tgt = int(ins.op_str, 16)
                    if lo <= tgt < hi and (tgt - lo) % 16 and tgt not in starts and after_end(tgt):
                        calls[tgt] = calls.get(tgt, 0) + 1
        starts |= {v for v in calls if (v - lo) % 16}
    starts = sorted(starts)

    # file-name strings -> their VAs
    names = {}
    for m in re.finditer(rb"\0([A-Za-z_?][\w?-]*\.(?:c|cpp))\0", d):
        o = m.start() + 1
        for name, va, vs, raw, rs in pe.sections:
            if raw <= o < raw + rs:
                names[pe.base + va + o - raw] = m.group(1).decode()
    unit = {}
    for va, name in names.items():
        key = struct.pack("<I", va)
        for m in re.finditer(re.escape(key), text):
            if m.start() > 0 and text[m.start() - 1] == 0x68:  # push imm32
                f = starts[bisect_right(starts, lo + m.start()) - 1]
                unit.setdefault(f, {}).setdefault(name, 0)
                unit[f][name] += 1
    label = {f: max(c, key=c.get) for f, c in unit.items()}

    # fill gaps between functions of the same unit
    labelled = [f for f in starts if f in label]
    filled = dict(label)
    for a, b in zip(labelled, labelled[1:]):
        if label[a] == label[b]:
            for f in starts[starts.index(a) + 1 : starts.index(b)]:
                filled[f] = label[a] + "?"

    print("start,end,size,calls,ptr,unit")
    for i, f in enumerate(starts):
        end = starts[i + 1] if i + 1 < len(starts) else hi
        print(f"{f:08x},{end:08x},{end - f},{calls.get(f, 0)},{int(f in ptrs)},{filled.get(f, '')}")


if __name__ == "__main__":
    main()
