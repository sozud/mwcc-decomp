#!/usr/bin/env python3
"""Which of a unit's CError_PS2_SHIFT regions mwccpsp b219 follows too.

    shifts.py [-j 3] [--apply] UNIT_PATH_SUFFIX ...

For each `#define CError_PS2_SHIFT N` (N not 0) of the unit, a copy that also sets
CError_PSP_SHIFT to N there (before the next line of code, so outside any #if MWCCPS2 block)
and back to 0 where CError_PS2_SHIFT goes back to 0 is compiled and compared like flips.py. The
regions that only gain are tried together; --apply writes them into the unit.
"""

import argparse
import concurrent.futures as cf
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import flips  # noqa: E402
import pspre  # noqa: E402

SET = re.compile(r"^\s*#\s*define\s+CError_PS2_SHIFT\s+(.+?)\s*(//.*)?$")


def code_after(lines, i):
    j = i + 1
    while j < len(lines) and (lines[j].lstrip().startswith("#") or not lines[j].strip()):
        j += 1
    return j


def regions(lines):
    out = []
    for i, l in enumerate(lines):
        m = SET.match(l)
        if not m or m.group(1) in ("0", "(0)"):
            continue
        end = next((k for k in range(i + 1, len(lines)) if SET.match(lines[k])), None)
        if end is None:
            continue
        out.append((i, end, m.group(1)))
    return out


def with_regions(lines, sel):
    ins = []
    for i, end, val in sel:
        ins.append(
            (code_after(lines, i), f"#undef CError_PSP_SHIFT\n#define CError_PSP_SHIFT {val} // b219 asserts too")
        )
        ins.append((code_after(lines, end), "#undef CError_PSP_SHIFT\n#define CError_PSP_SHIFT 0"))
    new = list(lines)
    for k, text in sorted(ins, key=lambda x: -x[0]):
        new[k:k] = text.split("\n")
    return new


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("units", nargs="+")
    ap.add_argument("-j", type=int, default=3)
    ap.add_argument("--apply", action="store_true")
    a = ap.parse_args()
    os.makedirs(os.path.join(REPO, "build", "flips"), exist_ok=True)
    p = pspre.Psp()
    paths = [u["path"] for u in json.load(open(os.path.join(REPO, pspre.CFG["units"])))]
    for suffix in a.units:
        path = next(x for x in paths if x.endswith(suffix))
        u = flips.Unit(p, path)
        regs = regions(u.lines)
        if not regs:
            continue
        base = u.build(u.lines, "sbase")
        if base is None:
            continue
        print(f"== {path}: {len(regs)} regions", flush=True)

        def one(r):
            return r, u.build(with_regions(u.lines, [r]), f"s{r[0]}")

        good = []
        with cf.ThreadPoolExecutor(a.j) as ex:
            for r, var in ex.map(one, regs):
                if var is None:
                    continue
                gain, lose = flips.summary(base, var)
                if gain:
                    print(f"  {r[0] + 1}: {r[2]} +{len(gain)} ({sum(s for _, s in gain)} B) -{len(lose)}", flush=True)
                if gain and not lose:
                    good.append(r)
        if not good:
            continue
        var = u.build(with_regions(u.lines, good), "sall")
        gain, lose = flips.summary(base, var) if var else ([], ["error"])
        print(f"  together: +{len(gain)} ({sum(s for _, s in gain)} B) -{len(lose)}", flush=True)
        if a.apply and gain and not lose:
            open(os.path.join(REPO, path), "w", encoding="latin1").write("\n".join(with_regions(u.lines, good)))
            print(f"  APPLIED {path} {sum(s for _, s in gain)}", flush=True)


if __name__ == "__main__":
    main()
