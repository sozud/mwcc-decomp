#!/usr/bin/env python3
"""Find the functions that differ from b87 only in assert line numbers, and shift them.

    assertlines.py [--apply]

For each function the exact tool compared and found different (build/exact/b87/match.csv:
run exact.py b87 first), our instructions and the original's are compared (fn.py's relocation);
a function whose only differing instructions are the line operands of CError_Internal calls
(and the file name string, which our map may not name) is listed as `UNIT NAME shifts [N]`.
--apply puts `#undef CError_B87_SHIFT / #define CError_B87_SHIFT N // b87 asserts` before each
definition of such a function with a single shift and the reset to 0 after its closing brace (as
b95's re/apply_assert_shifts.py does for CError_B95_SHIFT).
"""

import argparse
import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import fn  # noqa: E402

PUSH = re.compile(r"^push (0x[0-9a-f]+|\d+)$")
JUMP = re.compile(r"^jmp dword ptr \[(\w+\*4) \+ [^\]]+\]$")


def shifts_of(theirs, mine):
    for side in (theirs, mine):
        while side and side[-1] in ("nop", "int3"):
            side.pop()
    if len(mine) != len(theirs):
        return None
    shifts = []
    for k, (x, y) in enumerate(zip(theirs, mine)):
        if x == y:
            continue
        mx, my = PUSH.match(x), PUSH.match(y)
        if mx and my and k + 2 < len(mine) and mine[k + 2] == "call CError_Internal":
            shifts.append(int(mx.group(1), 0) - int(my.group(1), 0))
        elif x.startswith("push ") and k + 1 < len(mine) and mine[k + 1] == "call CError_Internal":
            continue  # the file name string
        elif JUMP.match(x) and JUMP.match(y) and JUMP.match(x).group(1) == JUMP.match(y).group(1):
            continue  # a switch's jump table (our map may not name it)
        else:
            return None
    return shifts


def apply(unit, name, shift):
    path = os.path.join(REPO, unit)
    lines = open(path).read().split("\n")
    defs = [
        i
        for i, l in enumerate(lines)
        if re.match(rf"^(static |inline |extern )*[A-Za-z_][\w \*]*\b{re.escape(name)}\(", l)
        and not l.rstrip().endswith(";")
    ]
    if not defs or any("b87 asserts" in lines[i - 1] for i in defs if i):
        print(f"{unit} {name}: {len(defs)} definitions or already shifted, skipped", file=sys.stderr)
        return False
    # every definition (the #if variants of other builds never add CError_B87_SHIFT)
    for start in reversed(defs):
        end = next(i for i in range(start, len(lines)) if lines[i] == "}")
        lines.insert(end + 1, "#undef CError_B87_SHIFT\n#define CError_B87_SHIFT 0")
        lines.insert(start, f"#undef CError_B87_SHIFT\n#define CError_B87_SHIFT {shift} // b87 asserts")
    open(path, "w").write("\n".join(lines))
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    b = fn.Build("b87")
    objdir = os.path.join(REPO, "build", "exact", "b87", "obj")
    units = json.load(open(os.path.join(REPO, "config", "PS2_3_0_1b87", "native", "exact_units.json")))
    path_of = {u["path"].replace("/", "_") + ".obj": u["path"] for u in units}
    found, applied = [], 0
    for r in csv.DictReader(open(os.path.join(REPO, "build", "exact", "b87", "match.csv"))):
        if r["status"] == "match":
            continue
        st, size = b.extent(int(r["address"], 16))
        theirs = fn.lines(b.pe.read(st, size), st, b.name)
        f, data, _ = fn.ours(r["name"], objdir, b, st)
        if data is None:
            continue
        s = shifts_of(theirs, fn.lines(data, st, b.name))
        if s:
            unit = path_of.get(r["object"], r["object"])
            name = r["name"].split("/")[-1]
            print(f"{unit} {name} shifts {sorted(set(s))}")
            found.append((unit, name, sorted(set(s))))
    if a.apply:
        for unit, name, s in found:
            if len(s) == 1 and apply(unit, name, s[0]):
                applied += 1
    print(f"{len(found)} functions differ only in assert lines" + (f"; {applied} shifted" if a.apply else ""))


if __name__ == "__main__":
    main()
