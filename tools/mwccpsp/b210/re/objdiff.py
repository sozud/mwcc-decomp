#!/usr/bin/env python3
"""Which of our functions compile differently for 210 and 219.

    objdiff.py [--build 210] [--base mwccpsp] [UNIT ...]

Compares exact.py's objects for mwccpsp (build/exact/mwccpsp/obj, 219) and psp210
(build/exact/psp210/obj) function by function, relocation slots masked, and lists every function
whose code differs, with its `push N -> M` changes (assertion lines) when that is all. Run both
exact.py builds first. Against assert_shifts.py's list (what differs between the originals) this
shows a MWCCPSP_B210 guard or a CError_P210_SHIFT that reaches too far or not far enough.
--build N compares build N's objects (build/exact/pspN/obj) instead, and --base the objects of
another exact.py compiler (psp210 for build 205's MWCCPSP_B205 guards).
"""

import difflib
import os
import sys

import capstone

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
from coff import Object  # noqa: E402
from match import c_name, functions_of  # noqa: E402

CS = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def funcs(path):
    o = Object(path)
    out = {}
    for s, sec, start, end in functions_of(o):
        sc = o.section(sec)
        data = bytearray(sc.data[start:end])
        for off, si, typ in sc.relocs:
            if start <= off < end:
                data[off - start : off - start + 4] = b"\0\0\0\0"
        out[c_name(s.name)] = [(i.mnemonic, i.op_str) for i in CS.disasm(bytes(data), 0)]
    return out


def main():
    args, build, base = sys.argv[1:], 210, "mwccpsp"
    while args[:1] in (["--build"], ["--base"]):
        if args[0] == "--build":
            build = int(args[1])
        else:
            base = args[1]
        args = args[2:]
    a_dir = os.path.join(REPO, "build", "exact", base, "obj")
    b_dir = os.path.join(REPO, "build", "exact", f"psp{build}", "obj")
    for f in sorted(os.listdir(b_dir)):
        if args and not any(f.endswith(u.replace("/", "_") + ".obj") for u in args):
            continue
        if not os.path.exists(os.path.join(a_dir, f)):
            continue
        fa, fb = funcs(os.path.join(a_dir, f)), funcs(os.path.join(b_dir, f))
        for name in sorted(set(fa) | set(fb)):
            x, y = fa.get(name), fb.get(name)
            if x == y:
                continue
            if x is None or y is None:
                print(f"{f} {name}: only in {build if x is None else base}")
                continue
            pushes, other = set(), False
            for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, x, y, autojunk=False).get_opcodes():
                if op == "equal":
                    continue
                if op == "replace" and i2 - i1 == j2 - j1:
                    for p, q in zip(x[i1:i2], y[j1:j2]):
                        if p[0] == q[0] == "push" and p[1].startswith("0x") and q[1].startswith("0x"):
                            pushes.add(int(q[1], 16) - int(p[1], 16))
                        else:
                            other = True
                else:
                    other = True
            print(f"{f} {name}: shifts {sorted(pushes)}{' and more' if other else ''}")


if __name__ == "__main__":
    main()
