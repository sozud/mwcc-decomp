#!/usr/bin/env python3
"""Assertion lines of ours that b137 numbers differently (tools/mwccpsp/b210/re/assert_shifts.py for b137).

    assert_shifts.py [--prefix src/compiler/frontend/] [--apply [--all]]

For every function exact.py's last arm137 run compared and found different (build/exact/arm137/match.csv)
whose source starts with PREFIX, ours (build/exact/arm137/obj) is diffed with b137's: an instruction pair
`push N` / `push M` with both under 0x4000 is an assertion's line (CError_Internal(file, line)), and
addresses on either side compare equal (exact.py checks the relocations). Lists each such function with
its shifts (b137's line minus ours) and whether that is all that differs.

--apply puts `#undef CError_ARM_SHIFT / #define CError_ARM_SHIFT N // b137 asserts` under #if MWCC_ARM
before each function whose only difference is a single shift (--all: whatever else differs) and the reset to 0 after its closing brace (as b210's
assert_shifts.py places CError_P210_SHIFT). Rerun exact.py arm137 between rounds: a shift adds to one
already there.
"""

import argparse
import csv
import difflib
import importlib.util
import json
import os
import re
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
# this directory's fn.py (b95's fn.py with b137's map), loaded by path: it imports b95's as fn
_spec = importlib.util.spec_from_file_location("arm_fn", os.path.join(HERE, "fn.py"))
armfn = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(armfn)
fn = armfn.fn
MACRO = "CError_ARM_SHIFT"
ADDR = re.compile(r"\?\d+|0x[0-9a-f]{6,8}|[A-Za-z_?$@.][\w?$@.]*(\+0x[0-9a-f]+)?")


def norm(line):
    m, _, ops = line.partition(" ")
    if m == "push" and re.fullmatch(r"0x[0-9a-f]{1,4}", ops):
        return line
    return m + " " + ADDR.sub("A", ops)


def shifts_of(b, row, objdir):
    a = int(row["address"], 16)
    start, size = b.extent(a)
    theirs = [x for x in fn.lines(b.pe.read(start, size), start, b.name) if x not in ("nop", "int3")]
    _, data, _ = fn.ours(row["name"], objdir, b, start)
    if data is None:
        return None
    mine = [x for x in fn.lines(data, start, b.name) if x not in ("nop", "int3")]
    ta, tb = [norm(x) for x in mine], [norm(x) for x in theirs]
    found, other = set(), False
    for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, ta, tb, autojunk=False).get_opcodes():
        if op == "equal":
            continue
        if op == "replace" and i2 - i1 == j2 - j1:
            for x, y in zip(range(i1, i2), range(j1, j2)):
                p, q = ta[x].split(" ", 1), tb[y].split(" ", 1)
                if (
                    p[0] == q[0] == "push"
                    and re.fullmatch(r"0x[0-9a-f]{1,4}", p[1] or "")
                    and re.fullmatch(r"0x[0-9a-f]{1,4}", q[1] or "")
                ):
                    found.add(int(q[1], 16) - int(p[1], 16))
                    continue
                other = True
        else:
            other = True
    return sorted(found), other


def apply(path, name, sh):
    lines = open(os.path.join(REPO, path)).read().split("\n")

    def is_definition(k):
        for l in lines[k : k + 8]:
            l = l.split("//")[0].rstrip()
            if l.endswith(";"):
                return False
            if l.endswith("{"):
                return True
        return False

    defs = [
        k
        for k, l in enumerate(lines)
        if re.match(rf"^(static |inline |extern )*[A-Za-z_][\w \*]*\b{re.escape(name)}\(", l) and is_definition(k)
    ]
    if len(defs) != 1:
        print(f"  {path} {name}: {len(defs)} definitions, skipped")
        return
    start = defs[0]
    end = next(k for k in range(start, len(lines)) if lines[k] == "}")
    if any("// b137 asserts" in lines[k] for k in range(max(0, start - 4), start)):
        print(f"  {path} {name}: already shifted, skipped")
        return
    lines.insert(end + 1, f"#if MWCC_ARM\n#undef {MACRO}\n#define {MACRO} 0\n#endif")
    lines.insert(start, f"#if MWCC_ARM\n#undef {MACRO}\n#define {MACRO} {sh} // b137 asserts\n#endif")
    open(os.path.join(REPO, path), "w").write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--prefix", default="src/compiler/frontend/")
    ap.add_argument("--apply", action="store_true")
    ap.add_argument("--all", action="store_true", help="also apply where more than the lines differs")
    a = ap.parse_args()
    b = fn.Build("b95")
    units = json.load(open(os.path.join(REPO, "config", "ARM_3_0_b137", "exact_units.json")))
    src = {u["path"].replace("/", "_") + ".obj": u["path"] for u in units}
    objdir = os.path.join(REPO, "build", "exact", "arm137", "obj")
    rows = [r for r in csv.DictReader(open(os.path.join(REPO, "build", "exact", "arm137", "match.csv")))]
    with tempfile.TemporaryDirectory() as tmp:
        for r in rows:
            path = src.get(r["object"])
            if r["status"] == "match" or not path or not path.startswith(a.prefix):
                continue
            one = os.path.join(tmp, r["object"])
            if not os.path.exists(one):
                for f in os.listdir(tmp):
                    os.unlink(os.path.join(tmp, f))
                os.symlink(os.path.join(objdir, r["object"]), one)
            got = shifts_of(b, r, tmp)
            if not got or not got[0]:
                continue
            sh, other = got
            name = r["name"].split("/")[-1]
            print(f"{r['address']} {name} {path} shifts {sh}{' and more' if other else ''}")
            if a.apply and len(sh) == 1 and (a.all or not other):
                apply(path, name, sh[0])


if __name__ == "__main__":
    main()
