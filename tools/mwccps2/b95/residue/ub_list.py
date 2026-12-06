#!/usr/bin/env python3
"""Write tools/mwccps2/b95/corpus-ub.txt from replay.py's classification and the captures'
nondeterministic.txt.

    ub_list.py [--classified build/b95-residue-only.txt] [--corpus build/mwccps2-b95-corpus]
"""

import argparse
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))

HEADER = """\
# b95 corpus cases whose expected output depends on memory b95 never initialised, so the native
# (which takes b95's usual value) cannot match them deterministically. One per line: case (the
# corpus directory's first 12 hex digits), kind, b95 addresses, evidence, target.
#
# operand-residue: func_004C3C60 (0x4CDDA0) builds a memory operand (0x4CDDBF) or an immediate
# (0x4CDDF4), and func_004C3D50 (0x4CDEC0) / func_004C3D90 (0x4CDF20) an immediate, without
# writing its class byte and flags word: they are an earlier call's stack data
# (often a heap pointer's high half), and copy propagation tests `flags & 8` on every operand of a
# use. Evidence: tools/mwccps2/b95/residue/replay.py runs a copy of the original that records the
# words it reads there without disturbing the stack (recorder.py; its object is still expected.o)
# and replays them into the native (MWCCPS2_B119_RESIDUE, src/psp/backend/VReg.c): with them the
# native's object equals expected.o (N = residue words).
#
# environment-dependent: the original's own object changes with its working directory's path or
# its environment (capture's second compile from a much longer path, or replay.py's directory),
# from the same residue.
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--classified", default=os.path.join(REPO, "build", "b95-residue-only.txt"))
    ap.add_argument("--corpus", default=os.path.join(REPO, "build", "mwccps2-b95-corpus"))
    ap.add_argument("-o", default=os.path.join(HERE, "..", "corpus-ub.txt"))
    a = ap.parse_args()
    rows = {}
    for line in open(os.path.join(a.corpus, "nondeterministic.txt")):
        p = line.split()
        if p:
            rows[p[0]] = (
                "environment-dependent",
                "0x4CDDBF,0x4CDDF4,0x4CDEE3,0x4CDF3C",
                "the original's object differs compiled from a longer path",
            )
    for line in open(a.classified):
        st, cid, target, n = line.split()
        if st == "residue-only":
            rows.setdefault(
                cid,
                (
                    "operand-residue",
                    "0x4CDDBF,0x4CDDF4,0x4CDEE3,0x4CDF3C",
                    f"replay of the original's {n} residue words -> expected.o",
                ),
            )
        elif st == "orig-differs":
            rows.setdefault(
                cid,
                (
                    "environment-dependent",
                    "0x4CDDBF,0x4CDDF4,0x4CDEE3,0x4CDF3C",
                    "the original's object differs compiled in replay.py's directory",
                ),
            )
    out = [HEADER]
    for cid, (kind, addrs, ev) in sorted(rows.items(), key=lambda r: (r[1][0], r[0])):
        meta = json.load(open(os.path.join(a.corpus, cid, "args.json")))
        target = meta.get("target", "")
        if meta.get("variant"):
            target += f" ({meta['variant']})"
        out.append(f"{cid[:12]}  {kind}  {addrs}  {ev}  {target}\n")
    open(a.o, "w").write("".join(out))
    print(f"{len(rows)} cases -> {a.o}")


if __name__ == "__main__":
    main()
