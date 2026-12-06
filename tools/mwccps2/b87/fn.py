#!/usr/bin/env python3
"""Show or diff one b87 function: the original's x86 code against ours (CW 8.3 objects).

    fn.py NAME|0xADDR [--orig] [--b95] [--vs-b95] [--obj DIR] [-n]

NAME is looked up in config/PS2_3_0_1b87/native/symbols.txt (Unit.c/name for statics); the
function's extent comes from config/PS2_3_0_1b87/native/functions.csv. Ours is read from the
objects exact.py compiled (build/exact/b87/obj, host CW 8.3), so rerun
exact.py b87 after editing a unit. Operands that are addresses are written as names where the
b87 map knows them (relocations in ours), so a diff shows code differences, not placement.

--orig prints only the original; --b95 prints b95's function with the same name (b95's map);
--vs-b95 diffs b95's original against b87's (what changed between the builds).
Needs capstone (the repository's venv: .venv/bin/python).
"""

import argparse
import bisect
import csv
import difflib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from coff import REL_DIR32, Object  # noqa: E402
from match import c_name, functions_of, load_symbols  # noqa: E402
from pe import PE  # noqa: E402

CFG = {
    "b87": ("orig/PS2_3_0_1_b87/mwccps2.exe", "config/PS2_3_0_1b87/native"),
    "b95": ("orig/PS2_3_0_1_b95/mwccps2.exe", "config/PS2_3_0_1b95/native"),
}


class Build:
    def __init__(self, key):
        exe, cfg = CFG[key]
        self.pe = PE(os.path.join(REPO, exe))
        self.syms = load_symbols(os.path.join(REPO, cfg, "symbols.txt"))
        self.by_addr = {}
        for k, v in sorted(self.syms.items(), key=lambda kv: (kv[0].startswith(("func_", "data_")), kv[0])):
            self.by_addr.setdefault(v, k.split("/")[-1])
        rows = list(csv.DictReader(open(os.path.join(REPO, cfg, "functions.csv"))))
        self.fstart = [int(r["start"], 16) for r in rows]
        self.fsize = [int(r["size"]) for r in rows]

    def extent(self, a):
        i = bisect.bisect_right(self.fstart, a) - 1
        if i >= 0 and self.fstart[i] == a:
            return a, self.fsize[i]
        return a, (self.fstart[i + 1] - a if i + 1 < len(self.fstart) else 0x100)

    def name(self, v):
        if v in self.by_addr:
            return self.by_addr[v]
        if 0xEE0000 <= v < 0xEE0100:
            return f"?{v - 0xEE0000}"
        if not hasattr(self, "_keys"):
            self._keys = sorted(self.by_addr)
        i = bisect.bisect_right(self._keys, v) - 1
        if i >= 0 and v - self._keys[i] < 0x400 and not (0x401000 <= v < 0x5A8000):
            return f"{self.by_addr[self._keys[i]]}+{v - self._keys[i]:#x}"
        return None


def lines(code, addr, namer):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []

    def sub(m):
        v = int(m.group(0), 16)
        if addr <= v < addr + len(code):
            return f".+{v - addr:#x}"
        n = namer(v)
        return n if n else m.group(0)

    for ins in md.disasm(code, addr):
        op = re.sub(r"0x[0-9a-f]{5,8}", sub, ins.op_str)
        out.append(f"{ins.mnemonic} {op}".strip())
    return out


def ours(name, objdir, build, addr):
    """Our function's bytes relocated to addr with the b87 map (unknown targets: 0xEE0000nn)."""
    want = name.split("/")[-1]
    for f in sorted(os.listdir(objdir)):
        if not f.endswith(".obj"):
            continue
        o = Object(os.path.join(objdir, f))
        unit = f.split("_")[-1][: -len(".obj")]
        for s, sec, start, end in functions_of(o):
            if c_name(s.name) != want:
                continue
            sc = o.section(sec)
            data = bytearray(sc.data[start:end])
            unknown = []
            for off, si, typ in sc.relocs:
                if not start <= off < end:
                    continue
                t = o.symbols[si]
                tn = c_name(t.name)
                tgt = build.syms.get(f"{unit}/{tn}") if t.cls == 3 else None
                if tgt is None:
                    tgt = build.syms.get(tn)
                if tgt is None and t.defined and o.section(t.section) is sc:
                    tgt = addr + t.value - start  # a label in this function (jump tables live elsewhere)
                o_ = off - start
                addend = struct.unpack_from("<i", data, o_)[0]
                if tgt is None:
                    unknown.append(tn)
                    tgt = 0xEE0000 + len(unknown) - 1
                v = tgt + addend if typ == REL_DIR32 else tgt + addend - (addr + o_ + 4)
                struct.pack_into("<I", data, o_, v & 0xFFFFFFFF)
            return f, bytes(data), unknown
    return None, None, None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("--orig", action="store_true")
    ap.add_argument("--b95", action="store_true")
    ap.add_argument("--vs-b95", action="store_true")
    ap.add_argument("--obj", default=os.path.join(REPO, "build", "exact", "b87", "obj"))
    ap.add_argument("-n", type=int, default=3, help="diff context")
    a = ap.parse_args()
    b = Build("b95" if a.b95 else "b87")
    if a.name.startswith("0x"):
        addr = int(a.name, 16)
        name = b.name(addr) or a.name
    else:
        name = a.name
        addr = b.syms.get(name)
        if addr is None:
            cands = [k for k in b.syms if k.split("/")[-1] == name]
            if len(cands) == 1:
                name, addr = cands[0], b.syms[cands[0]]
        if addr is None:
            sys.exit(f"{name}: no address in the {'b95' if a.b95 else 'b87'} map")
    start, size = b.extent(addr)
    code = b.pe.read(start, size)
    theirs = lines(code, start, b.name)
    print(f"{name} @ {start:#x} size {size}")
    if a.vs_b95:
        o = Build("b95")
        oa = o.syms.get(name)
        if oa is None:  # b95's counterpart by the pairing (gen_config.py)
            for r in csv.DictReader(open(os.path.join(REPO, "config", "PS2_3_0_1b87", "native", "pairs.csv"))):
                if int(r["b87"], 16) == start and r["b95"]:
                    oa = int(r["b95"], 16)
        if oa is None:
            sys.exit(f"{name}: no b95 counterpart")
        os_, osz = o.extent(oa)
        old = lines(o.pe.read(os_, osz), os_, o.name)
        for l in difflib.unified_diff(old, theirs, "b95", "b87", n=a.n, lineterm=""):
            print(l)
        return
    if a.orig or a.b95:
        print("\n".join(theirs))
        return
    f, data, unknown = ours(name, a.obj, b, start)
    if data is None:
        print("(no function of ours by that name)")
        print("\n".join(theirs))
        return
    mine = lines(data, start, b.name)
    while mine and mine[-1] in ("nop", "int3"):
        mine.pop()
    while theirs and theirs[-1] in ("nop", "int3"):
        theirs.pop()
    print(
        f"ours: {f} ({len(data)} bytes)"
        + (f"; unknown targets: {', '.join(f'?{i}={n}' for i, n in enumerate(unknown))}" if unknown else "")
    )
    if theirs == mine:
        print("identical")
    for l in difflib.unified_diff(theirs, mine, "b87", "ours", n=a.n, lineterm=""):
        print(l)


if __name__ == "__main__":
    main()
