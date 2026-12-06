#!/usr/bin/env python3
"""List the real opcodes (number -> name) the opcode table initializer defines, for b87 and b95,
and where b87's numbering departs from b95's (tools/mwccps2/b95/re/opnames.py for b95/b119).

    opnames.py [--dump b87|b95|b119]

The initializer calls two definers with the opcode number as the first pushed argument (pushed
last) and its name as the second; the calls are read with capstone.
"""

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from pe import PE  # noqa: E402

BUILDS = {
    "b87": ("orig/PS2_3_0_1_b87/mwccps2.exe", 0x47E3B0, 0x4873C0, (0x487470, 0x4873C0)),
    "b95": ("orig/PS2_3_0_1_b95/mwccps2.exe", 0x47E3E0, 0x487770, (0x487820, 0x487770)),
    "b119": ("orig/PS2_3_0_1_b119/mwccps2.exe", 0x47C190, 0x485220, (0x4852C0, 0x485220)),
}


def names(build):
    exe, lo, hi, defs = BUILDS[build]
    pe = PE(os.path.join(REPO, exe))
    cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = {}
    pushes = []
    for i in cs.disasm(pe.read(lo, hi - lo), lo):
        if i.mnemonic == "push":
            pushes.append(i.op_str)
        elif i.mnemonic == "call":
            t = int(i.op_str, 16) if i.op_str.startswith("0x") else None
            if t in defs and len(pushes) >= 2:
                args = pushes[::-1]
                op = int(args[0], 0)
                try:
                    name = pe.read(int(args[1], 0), 32).split(b"\0")[0].decode()
                except Exception:
                    name = "?"
                out[op] = name
            pushes = []
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dump")
    a = ap.parse_args()
    if a.dump:
        for k, v in sorted(names(a.dump).items()):
            print(f"{k:#05x} {v}")
        return
    n95, n119 = names("b87"), names("b95")
    print(f"b87 {len(n95)} definitions (max {max(n95):#x}), b95 {len(n119)} (max {max(n119):#x})")
    inv95 = {}
    for k, v in n95.items():
        inv95.setdefault(v, []).append(k)
    shift = None
    for k in sorted(n119):
        v = n119[k]
        cands = inv95.get(v, [])
        d = None
        if cands:
            d = min((c - k for c in cands), key=abs)
        if d != shift:
            print(f"b95 {k:#05x} {v:12s} -> b87 {'' if d is None else hex(k + d)} (shift {d})")
            shift = d


if __name__ == "__main__":
    main()
