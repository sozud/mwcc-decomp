#!/usr/bin/env python3
"""Find (and fix) functions that differ from 2.3.3 only in assert line numbers.

    assertlines.py [--apply]

For each placed function of ours that differs, our instructions and the original's are compared
(fn.py's relocation); a function whose only differing instructions are the `push imm` line
operands of CError_Internal calls is listed with the line shifts. With --apply, each one with a
single shift gets `#undef CError_B233_SHIFT / #define CError_B233_SHIFT N` before its definition
and the reset to 0 after its closing brace (a definition line starting with the name's
declaration and the next `}` in column 0); CError_B233_SHIFT is 0 for every other build.
"""

import argparse
import collections
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import derive  # noqa: E402
import fn  # noqa: E402

PUSH = re.compile(r"^push (0x[0-9a-f]+|\d+)$")


def shifts_of(theirs, mine):
    if len(mine) != len(theirs):
        return None
    shifts = []
    for k, (x, y) in enumerate(zip(theirs, mine)):
        if x == y:
            continue
        mx, my = PUSH.match(x), PUSH.match(y)
        if mx and my and k + 2 < len(mine) and mine[k + 2] == "call CError_Internal":
            shifts.append(int(mx.group(1), 0) - int(my.group(1), 0))
        else:
            return None
    return shifts


def apply(path, name, shift):
    lines = open(path, encoding="latin1").read().split("\n")
    defs = [
        i
        for i, ln in enumerate(lines)
        if re.match(rf"^\s*(static |inline |extern )*[A-Za-z_][\w \*]*\b{re.escape(name)}\(", ln)
        and not ln.rstrip().endswith(";")
    ]
    if len(defs) != 1:
        return f"{len(defs)} definitions"
    start = defs[0]
    indent = re.match(r"\s*", lines[start]).group(0)
    end = next((i for i in range(start + 1, len(lines)) if lines[i] == indent + "}"), None)
    if end is None:
        return "no end"
    lines.insert(end + 1, "#undef CError_B233_SHIFT\n#define CError_B233_SHIFT 0")
    lines.insert(start, f"#undef CError_B233_SHIFT\n#define CError_B233_SHIFT ({shift}) // 2.3.3 asserts")
    open(path, "w", encoding="latin1").write("\n".join(lines))
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    m = fn.Map()
    obj_path = {}
    for u in json.load(open(os.path.join(derive.REPO, m.cfg["units"]))):
        obj_path[u["path"].replace("/", "_") + ".obj"] = u["path"]
    found = collections.defaultdict(list)
    for o, unit, s, sec, start, end, key, addr in fn.placed(m):
        if addr is None:
            continue
        st, size = m.extent(addr)
        code = m.pe.read(st, size)
        data, _ = fn.relocate(m, o, unit, sec, start, end, st, code)
        theirs = fn.lines(fn.trim(code, len(data)), st, m.name)
        mine = fn.lines(data, st, m.name)
        if theirs == mine:
            continue
        sh = shifts_of(theirs, mine)
        if sh:
            found[obj_path[os.path.basename(o.path)]].append((key.split("/")[-1], sorted(set(sh))))
    n = 0
    for path, fns in sorted(found.items()):
        for name, sh in fns:
            note = ""
            if a.apply:
                note = "several shifts" if len(sh) != 1 else apply(os.path.join(derive.REPO, path), name, sh[0])
                n += not note
            print(f"{path} {name} shifts {sh}" + (f"  (skipped: {note})" if note else ""))
    print(
        f"{sum(len(v) for v in found.values())} functions differ only in assert lines"
        + (f", {n} shifted" if a.apply else "")
    )


if __name__ == "__main__":
    main()
