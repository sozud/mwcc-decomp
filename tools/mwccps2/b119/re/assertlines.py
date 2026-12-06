#!/usr/bin/env python3
"""Find functions that differ from b119 only in assert line numbers.

    assertlines.py [--max-ndiff 8]

For each `differs` function of build/b119-status.csv (status.py), our instructions and the
original's are compared (fn.py's relocation); a function whose only differing instructions are
`push imm` operands of CError_Internal calls (the assert line) is listed with the line shifts:
the sources would match b119 with a CError_B119_SHIFT around them.
"""

import argparse
import collections
import csv
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
import fn  # noqa: E402

PUSH = re.compile(r"^push (0x[0-9a-f]+|\d+)$")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--max-ndiff", type=int, default=12)
    a = ap.parse_args()
    b = fn.Build("b119")
    objdir = os.path.join(REPO, "build", "exact", "b119", "obj")
    by_unit = collections.defaultdict(list)
    for r in csv.DictReader(open(os.path.join(REPO, "build", "b119-status.csv"))):
        if r["status"] == "differs" and int(r["ndiff"]) <= a.max_ndiff:
            by_unit[r["unit"]].append(r)
    found = 0
    for unit, rows in sorted(by_unit.items()):
        for r in rows:
            name = r["name"]
            start = int(r["b119"], 16)
            st, size = b.extent(start)
            theirs = fn.lines(b.pe.read(st, size), st, b.name)
            f, data, unknown = fn.ours(name, objdir, b, st)
            if data is None:
                continue
            mine = fn.lines(data, st, b.name)
            for side in (theirs, mine):
                while side and side[-1] in ("nop", "int3"):
                    side.pop()
            if len(mine) != len(theirs):
                continue
            shifts = []
            ok = True
            for k, (x, y) in enumerate(zip(theirs, mine)):
                if x == y:
                    continue
                mx, my = PUSH.match(x), PUSH.match(y)
                # an assert line: push line; push file; call CError_Internal
                if mx and my and k + 2 < len(mine) and mine[k + 2] == "call CError_Internal":
                    shifts.append(int(mx.group(1), 0) - int(my.group(1), 0))
                elif (
                    x.startswith("push ")
                    and y.startswith("push ?")
                    and k + 1 < len(mine)
                    and mine[k + 1] == "call CError_Internal"
                ):
                    continue  # the file name string (unnamed in our map)
                else:
                    ok = False
                    break
            if ok and shifts:
                found += 1
                print(f"{unit} {name} shifts {sorted(set(shifts))}")
    print(f"{found} functions differ only in assert lines")


if __name__ == "__main__":
    main()
