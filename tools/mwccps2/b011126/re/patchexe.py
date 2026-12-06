#!/usr/bin/env python3
"""Make a patched copy of the original 011126 to test a hypothesis about its behaviour.

    patchexe.py OUT_DIR VA=HEXBYTES [VA=HEXBYTES ...]

Copies orig/PS2_3_0_011126/{mwccps2.exe,LMGR326B.dll} to OUT_DIR and writes each HEXBYTES at its
virtual address (e.g. 0x571430=cc to trap on entering a function, or 0x5714df=9090 to remove a
jump). Run the copy under wibo like the original. A research aid only: nothing uses its output.
"""

import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
from pe import PE  # noqa: E402

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
src = os.path.join(REPO, "orig", "PS2_3_0_011126")
for f in ("mwccps2.exe", "LMGR326B.dll"):
    shutil.copy(os.path.join(src, f), out)
pe = PE(os.path.join(src, "mwccps2.exe"))
data = bytearray(open(os.path.join(out, "mwccps2.exe"), "rb").read())
for arg in sys.argv[2:]:
    va, hexb = arg.split("=")
    va = int(va, 16)
    b = bytes.fromhex(hexb)
    for n, v, vs, o, rs in pe.sections:
        if pe.base + v <= va < pe.base + v + vs:
            data[o + va - pe.base - v : o + va - pe.base - v + len(b)] = b
            break
    else:
        sys.exit(f"0x{va:x}: not in the exe")
open(os.path.join(out, "mwccps2.exe"), "wb").write(data)
