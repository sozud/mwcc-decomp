#!/usr/bin/env python3
"""Diff a 3.0 011126 function's x86 code against its 3.0.1 020123 counterpart.

    fdiff.py OLD_ADDR [--context N]      one function (its 011126 address)
    fdiff.py --list                       every unmatched 011126 function with its 020123 range and size change

The 020123 range of an unmatched function is the gap between its matched neighbours (match011126.csv).
Addresses in operands are replaced by names where symbols know them (011126 names for 011126, the
translated names for 020123), so the diff shows what changed rather than where things moved.
"""

import argparse
import csv
import difflib
import os
import re
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
B = os.path.normpath(os.path.join(HERE, ".."))
REPO = os.path.normpath(os.path.join(B, "..", "..", ".."))
EXE69 = os.path.join(REPO, "orig", "PS2_3_0_011126", "mwccps2.exe")
EXEN = os.path.join(REPO, "orig", "PS2_3_0_1_020123", "mwccps2.exe")


def load_syms(d):
    out = {}
    for f in ("symbols.manual.txt", "symbols.derived.txt", "symbols.txt", "symbols.guess.txt", "symbols.guess145.txt"):
        p = os.path.join(d, f)
        if not os.path.exists(p):
            continue
        for line in open(p):
            m = re.match(r"([\w./+$?@-]+)\s*=\s*(0x[0-9A-Fa-f]+)\s*;", line.split("//")[0].strip())
            if m:
                out.setdefault(int(m.group(2), 16), m.group(1).split("/")[-1])
    return out


def ranges():
    rows = list(csv.DictReader(open(os.path.join(B, "match011126.csv"))))
    out = {}
    for i, r in enumerate(rows):
        a, n = int(r["old_start"], 16), int(r["old_size"])
        if r["new_start"]:
            out[a] = (n, int(r["new_start"], 16), int(r["new_start"], 16) + n)
            continue
        prev = next((rows[j] for j in range(i - 1, -1, -1) if rows[j]["new_start"]), None)
        nxt = next((rows[j] for j in range(i + 1, len(rows)) if rows[j]["new_start"]), None)
        lo = int(prev["new_start"], 16) + int(prev["old_size"]) if prev else None
        hi = int(nxt["new_start"], 16) if nxt else None
        # several unmatched in a row share the gap: offset by the b69 distance from the gap start
        p69 = int(prev["old_start"], 16) + int(prev["old_size"]) if prev else a
        n69 = int(nxt["old_start"], 16) if nxt else a + n
        out[a] = (n, lo, hi, p69, n69)
    return out


def disasm(exe, lo, hi, syms):
    p = subprocess.run(
        ["objdump", "-d", "--no-show-raw-insn", f"--start-address=0x{lo:x}", f"--stop-address=0x{hi:x}", exe],
        capture_output=True,
        text=True,
    )
    out = []
    for line in p.stdout.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+(.*)$", line)
        if not m:
            continue
        ins = re.sub(r"\s+", " ", m.group(2).split("<")[0]).strip()

        def name(mm):
            v = int(mm.group(0), 16)
            if v in syms:
                return syms[v]
            if lo <= v < hi:
                return f"L+{v - lo:x}"
            return "ADDR" if 0x400000 <= v < 0x600000 else mm.group(0)

        ins = re.sub(r"0x[0-9a-f]{6,8}\b", name, ins)
        out.append(ins)
    return out


def nr(ins):
    # stack slots and frame sizes move with the frame: mask them
    ins = re.sub(r"(-?0x[0-9a-f]+)?\(%esp(,[^)]*)?\)", "S(%esp)", ins)
    ins = re.sub(r"(subl|addl) \$0x[0-9a-f]+, %esp", r"\1 $F, %esp", ins)
    ins = re.sub(r"%[a-z]{2,3}\b", "%r", ins)
    return re.sub(r"L\+[0-9a-f]+", "L", ins)


PAD = re.compile(r"^(nop|leal \(%r(,%r)?\), %r|leal \(,?%r,?%r?\), %r|addb .*|int3)$")


def clean(lines):
    return [i for i in map(nr, lines) if not PAD.match(i)]


def ndiff(x, y):
    return sum(1 for l in difflib.unified_diff(x, y, n=0, lineterm="") if l[:1] in "+-" and l[:3] not in ("+++", "---"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("addr", nargs="?")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--context", type=int, default=3)
    ap.add_argument("--noreg", action="store_true", help="ignore register names, local labels and nops")
    ap.add_argument("--new", help="020123 start,end (hex) when the gap holds several functions")
    a = ap.parse_args()
    rg = ranges()
    s69 = load_syms(os.path.join(os.path.dirname(B), "b011126"))
    sN = load_syms(B)
    if a.list:
        for va, r in sorted(rg.items()):
            if len(r) == 5:
                n, lo, hi, p69, n69 = r
                print(
                    f"{va:08X} {n:6d} gap011126 {n69 - p69:6d} gap020123 {hi - lo:6d} delta {hi - lo - (n69 - p69):+5d} {s69.get(va, '?')}"
                )
        return
    va = int(a.addr, 16)
    r = rg[va]
    n = r[0]
    if a.new:
        lo, hi = (int(x, 16) for x in a.new.split(","))
    elif len(r) == 3:
        lo, hi = r[1], r[2]
    else:
        _, glo, ghi, p69, n69 = r
        if n69 - p69 == n:
            lo, hi = glo, ghi
        else:
            lo, hi = glo + (va - p69), glo + (va - p69) + n + (ghi - glo) - (n69 - p69)
            print(f"note: the gap holds several 011126 functions; guessing 020123 {lo:08X}..{hi:08X} (use --new)")
    x = disasm(EXE69, va, va + n, s69)
    y = disasm(EXEN, lo, hi, sN)
    if a.noreg:
        x, y = clean(x), clean(y)
    print(
        f"011126 {va:08X} ({n} bytes, {len(x)} insns) vs 020123 {lo:08X}..{hi:08X} ({hi - lo} bytes, {len(y)} insns): {s69.get(va, '?')}"
    )
    for line in difflib.unified_diff(x, y, "011126", "020123", n=a.context, lineterm=""):
        print(line)


if __name__ == "__main__":
    main()
