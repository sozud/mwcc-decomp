#!/usr/bin/env python3
"""The functions that flipping exactly these directive lines of a unit (as it is on disk) makes
match mwccpsp b219, and the ones it breaks (flips.py's comparison).

    tryset.py UNIT_PATH L1,L2,...
"""

import csv
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import flips  # noqa: E402
import pspre  # noqa: E402


def main():
    p = pspre.Psp()
    u = flips.Unit(p, sys.argv[1])
    if os.environ.get("TRYSET_CSV"):
        # the baseline from a match.csv (exact.py's), for when headers are changed in place
        obj = u.path.replace("/", "_") + ".obj"
        rows = [r for r in csv.DictReader(open(os.environ["TRYSET_CSV"])) if r["object"] == obj]
        base = {r["name"]: (r["status"], int(r["size"])) for r in rows}
    else:
        base = u.build(u.lines, "base")
    lines = list(u.lines)
    for n in map(int, sys.argv[2].split(",")) if len(sys.argv) > 2 and sys.argv[2] else []:
        lines[n - 1] = flips.flip(lines[n - 1])
    var = u.build(lines, "try")
    if base is None or var is None:
        sys.exit("compile error: " + getattr(u, "err", "")[-3000:])
    gain, lose = flips.summary(base, var)
    print(f"+{len(gain)} ({sum(s for _, s in gain)} B) -{len(lose)} ({sum(s for _, s in lose)} B)")
    for k, s in gain:
        print("  +", k, s)
    for k, s in lose:
        print("  -", k, s)


if __name__ == "__main__":
    main()
