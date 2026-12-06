#!/usr/bin/env python3
"""Assertion lines that moved between mwccpsp 219 and 210 (or another pair of builds).

    assert_shifts.py [--build 210] [--newer 219] [--apply]

align.py pairs 219's functions with 210's; in a pair that differs, an instruction pair
`push N` / `push M` with both under 0x4000 is an assertion's line (CError_Internal(file, line)
pushes it after the file name's address). Lists each such function with its shift (M - N) and
whether that is all that differs, named as exact.py's last psp210 run names it
(build/exact/psp210/match.csv, which also gives its object and so its source).

--apply puts `#undef CError_P210_SHIFT / #define CError_P210_SHIFT N // b210 asserts` before each
function with a single shift (found by `NAME(` at the start of a definition line) and the reset to
0 after its closing brace (the next `}` indented as the definition), unless it is already there.

--build N --newer M compares build N with build M instead (M's functions from
config/PSP_3_0_1bM/native when M is not 219), names them from exact.py's pspN run and writes
CError_PN_SHIFT: build 205 is compared with 210 (--build 205 --newer 210), its CError_P205_SHIFT
added on top of 210's CError_P210_SHIFT.
"""

import argparse
import csv
import difflib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
import align  # noqa: E402
import capstone  # noqa: E402

CS = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def shifts(newer=219):
    if newer == 219:
        exe, cfg = align.EXE219, align.CFG219
    else:
        exe = os.path.join(REPO, "orig", f"PSP_3_0_1_b{newer}", "mwccpsp.exe")
        cfg = os.path.join(REPO, "config", f"PSP_3_0_1b{newer}", "native")
    f219 = [int(r["start"], 16) for r in csv.DictReader(open(os.path.join(cfg, "functions.csv")))]
    a = align.Exe(exe, f219)
    b = align.Exe(align.EXE210, align.functions_210())
    ha = [a.insns(i) for i in range(len(a.starts))]
    hb = [b.insns(i) for i in range(len(b.starts))]
    out = []
    for i, j in align.align_lists(
        [hash(tuple(t for t, _ in f)) for f in ha], [hash(tuple(t for t, _ in f)) for f in hb]
    ):
        ta, tb = [t for t, _ in ha[i]], [t for t, _ in hb[j]]
        if ta == tb:
            continue

        def dis(e, k):
            s, en = e.starts[k], e.end(k)
            return list(CS.disasm(e.text[s - e.lo : en - e.lo], s))

        da, db = dis(a, i), dis(b, j)
        found, other = set(), False
        for op, i1, i2, j1, j2 in difflib.SequenceMatcher(None, ta, tb, autojunk=False).get_opcodes():
            if op == "equal":
                continue
            if op == "replace" and i2 - i1 == j2 - j1:
                for x, y in zip(range(i1, i2), range(j1, j2)):
                    p, q = da[x], db[y]
                    if p.mnemonic == q.mnemonic == "push" and p.op_str.startswith("0x") and q.op_str.startswith("0x"):
                        n, m = int(p.op_str, 16), int(q.op_str, 16)
                        if n < 0x4000 and m < 0x4000:
                            found.add(m - n)
                            continue
                    other = True
            else:
                other = True
        if found:
            out.append((a.starts[i], b.starts[j], sorted(found), other))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=int, default=210)
    ap.add_argument("--newer", type=int, default=219)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    align.set_build(a.build)
    macro = f"CError_P{a.build}_SHIFT"
    rows = {
        int(r["address"], 16): r
        for r in csv.DictReader(open(os.path.join(REPO, "build", "exact", f"psp{a.build}", "match.csv")))
    }
    units = json.load(open(os.path.join(REPO, "config", f"PSP_3_0_1b{a.build}", "native", "exact_units.json")))
    src = {u["path"].replace("/", "_") + ".obj": u["path"] for u in units}
    for a219, a210, sh, other in shifts(a.newer):
        r = rows.get(a210)
        name = r["name"].split("/")[-1] if r else None
        path = src.get(r["object"]) if r else None
        print(f"{a219:08X} {a210:08X} {name or '?'} {path or '?'} shifts {sh}{' and more' if other else ''}")
        if not a.apply or not name or not path or len(sh) != 1:
            continue
        lines = open(os.path.join(REPO, path)).read().split("\n")

        def is_definition(k):
            # the header runs to a `{` (a declaration's to a `;`)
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
            if re.match(rf"^\s*(static |inline |extern )*[A-Za-z_][\w \*]*\b{re.escape(name)}\(", l)
            and is_definition(k)
        ]
        if not defs:
            print(f"  {path} {name}: no definition, skipped")
            continue
        start = defs[0]
        indent = re.match(r"\s*", lines[start]).group(0)
        end = next(k for k in range(defs[-1], len(lines)) if lines[k] == indent + "}")
        if len(defs) > 1:
            # several definitions under #if: around the whole conditional (from the #if just
            # before the first, past comments, to the #endif just after the last's brace)
            # when there is one
            k = start - 1
            while k > 0 and lines[k].lstrip().startswith("//"):
                k -= 1
            if lines[k].startswith("#if"):
                start = k
                if end + 1 < len(lines) and lines[end + 1].startswith("#endif"):
                    end += 1
            else:
                # else the last one alone (the PSP one, after the PS2 builds' under #if)
                start = defs[-1]
                indent = re.match(r"\s*", lines[start]).group(0)
                end = next(k for k in range(start, len(lines)) if lines[k] == indent + "}")
        if any(macro in lines[k] for k in range(max(0, start - 2), start)):
            continue
        lines.insert(end + 1, f"#undef {macro}\n#define {macro} 0")
        lines.insert(start, f"#undef {macro}\n#define {macro} {sh[0]} // b{a.build} asserts")
        open(os.path.join(REPO, path), "w").write("\n".join(lines))


if __name__ == "__main__":
    main()
