#!/usr/bin/env python3
"""Diff two MIPS ELF objects function by function (a corpus case's expected.o against ours).

    objdiff.py EXPECTED.o ACTUAL.o [--all] [-n 3]
    objdiff.py --case CASE_DIR --cc COMPILER [--all]     compile the case first (one_case.sh)

Lists which sections and functions (STT_FUNC symbols, sized by st_size) differ and prints a
unified diff of the disassembly (capstone, MIPS64 little endian; relocations are not applied,
so a differing target shows as an equal 0 operand) of the first differing function, or of all
with --all. Needs capstone (.venv/bin/python).
"""

import argparse
import difflib
import os
import struct
import subprocess

import capstone


class Elf:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        assert d[:4] == b"\x7fELF" and d[4] == 1, f"{path}: not ELF32"
        shoff = struct.unpack_from("<I", d, 0x20)[0]
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x2E)
        self.secs = [struct.unpack_from("<IIIIIIIIII", d, shoff + i * shentsize) for i in range(shnum)]
        st = self.secs[shstrndx]
        self.names = [d[st[4] + s[0] : d.index(b"\0", st[4] + s[0])].decode() for s in self.secs]
        self.syms = []
        for i, s in enumerate(self.secs):
            if s[1] != 2:
                continue
            strtab = self.secs[s[6]]
            for k in range(s[5] // 16):
                no, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", d, s[4] + 16 * k)
                name = d[strtab[4] + no : d.index(b"\0", strtab[4] + no)].decode("latin1")
                self.syms.append((name, value, size, info & 0xF, shndx))

    def data(self, i):
        s = self.secs[i]
        return b"" if s[1] == 8 else self.d[s[4] : s[4] + s[5]]

    def functions(self):
        out = {}
        for name, value, size, typ, shndx in self.syms:
            if typ == 2 and 0 < shndx < len(self.secs):
                out[name] = (shndx, value, size)
        return out


def disasm(code, base=0):
    md = capstone.Cs(capstone.CS_ARCH_MIPS, capstone.CS_MODE_MIPS64 + capstone.CS_MODE_LITTLE_ENDIAN)
    out = []
    for o in range(0, len(code) - 3, 4):
        w = code[o : o + 4]
        ins = next(md.disasm(w, base + o), None)
        out.append(f"{ins.mnemonic} {ins.op_str}" if ins else f".word 0x{struct.unpack('<I', w)[0]:08x}")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("expected", nargs="?")
    ap.add_argument("actual", nargs="?")
    ap.add_argument("--case")
    ap.add_argument("--cc")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("-n", type=int, default=3)
    a = ap.parse_args()
    if a.case:
        here = os.path.dirname(os.path.abspath(__file__))
        out = subprocess.run(
            [os.path.join(here, "one_case.sh"), a.case, os.path.abspath(a.cc)], capture_output=True, text=True
        ).stdout
        work = out.splitlines()[0]
        a.expected, a.actual = os.path.join(a.case, "expected.o"), os.path.join(work, ".out", "result.o")
    e, g = Elf(a.expected), Elf(a.actual)
    for i, n in enumerate(e.names):
        if i < len(g.names) and g.names[i] == n and e.data(i) != g.data(i):
            print(f"section {n}: differs ({len(e.data(i))} vs {len(g.data(i))} bytes)")
    if e.names != g.names:
        print("section lists differ:", e.names, g.names)
    fe, fg = e.functions(), g.functions()
    shown = 0
    for name in fe:
        if name not in fg:
            print(f"{name}: only in expected")
            continue
        si, v, n = fe[name]
        sj, w, m = fg[name]
        ce, cg = e.data(si)[v : v + n], g.data(sj)[w : w + m]
        if ce == cg:
            continue
        print(f"{name}: differs ({n} vs {m} bytes)")
        if shown and not a.all:
            continue
        shown += 1
        for l in difflib.unified_diff(disasm(ce), disasm(cg), "expected", "ours", n=a.n, lineterm=""):
            print("   ", l)


if __name__ == "__main__":
    main()
