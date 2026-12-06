#!/usr/bin/env python3
"""Which `#if MWCCPS2` directives of a unit, made true for mwccpsp too, make more of it match b219.

    flips.py [-j 3] [--greedy] UNIT_PATH_SUFFIX ...

For each directive line of the unit (not its headers) that tests MWCCPS2, a copy of the unit with
that line taking the PS2 (b210) branch is compiled with the unit's mwccpsp host and flags and
compared with the original under the name map pspre.py uses (the last full exact.py run's
objects). Prints the functions each flip makes match and the ones it breaks. --greedy then applies
every flip that only gains, together, and reports that.
"""

import argparse
import concurrent.futures as cf
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import pspre  # noqa: E402
from coff import Object  # noqa: E402
from match import Resolver, check_relocs, compare  # noqa: E402

DIRECTIVE = re.compile(r"^(?!.*MWCCPSP_BUILD)\s*#\s*(if|elif|ifdef|ifndef)\b.*\bMWCCPS2\b")


def flip(line):
    m = re.match(r"^(\s*#\s*)(ifdef|ifndef)\s+MWCCPS2\s*$", line)
    if m:
        return f"{m.group(1)}if {'1' if m.group(2) == 'ifdef' else '0'}"
    line = re.sub(r"defined\s*\(\s*MWCCPS2\s*\)", "1", line)
    line = re.sub(r"defined\s+MWCCPS2\b", "1", line)
    line = re.sub(r"\bMWCCPS2\b", "1", line)
    line = re.sub(r"\bMWCCPS2_BUILD\b", "210", line)
    return line


class Unit:
    def __init__(self, p, path):
        units = json.load(open(os.path.join(REPO, pspre.CFG["units"])))
        self.u = next(u for u in units if u["path"] == path)
        self.p = p
        self.path = path
        self.name = self.u.get("unit", os.path.basename(path))
        self.lines = open(os.path.join(REPO, path), encoding="latin1").read().split("\n")

    def build(self, lines, tag):
        # the copy keeps the unit's file name (its __FILE__ strings are compared as data) in a
        # directory of its own; the unit's flags name its directory for its includes
        d = tempfile.mkdtemp(prefix="src_", dir=os.path.join(REPO, "build", "flips"))
        src = os.path.join(d, os.path.basename(self.path))
        obj = tempfile.mktemp(suffix=".obj", dir=os.path.join(REPO, "build", "flips"))
        open(src, "w", encoding="latin1").write("\n".join(lines))
        compilers = os.path.join(REPO, "build", "mwcc-compilers")
        args = [a.replace("$LIB", os.path.join(compilers, "lib")) for a in self.u["args"]]
        cmd = [os.path.join(REPO, "build/tools/wibo"), os.path.join(compilers, self.u["host"], "mwcc.exe")]
        cmd += ["-c", *args, os.path.relpath(src, REPO), "-o", obj]
        try:
            r = subprocess.run(
                cmd, cwd=REPO, env=dict(os.environ, MWCIncludes="include/libc"), capture_output=True, timeout=900
            )
        finally:
            os.remove(src)
            os.rmdir(d)
        if r.returncode or not os.path.exists(obj):
            self.err = (r.stdout + r.stderr).decode("latin1")
            return None
        o = Object(obj)
        rows = compare([(o, self.name)], self.p.syms, self.p.pe, Resolver(), check_relocs)
        os.remove(obj)
        return {r[0]: (r[3], r[2]) for r in rows}


def summary(base, var):
    gain = [(k, var[k][1]) for k in var if var[k][0] == "match" and base.get(k, ("",))[0] != "match"]
    lose = [(k, base[k][1]) for k in base if base[k][0] == "match" and var.get(k, ("",))[0] != "match"]
    return gain, lose


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("units", nargs="+")
    ap.add_argument("-j", type=int, default=3)
    ap.add_argument("--greedy", action="store_true")
    a = ap.parse_args()
    os.makedirs(os.path.join(REPO, "build", "flips"), exist_ok=True)
    p = pspre.Psp()
    paths = [u["path"] for u in json.load(open(os.path.join(REPO, pspre.CFG["units"])))]
    for suffix in a.units:
        path = next(x for x in paths if x.endswith(suffix))
        u = Unit(p, path)
        base = u.build(u.lines, "base")
        if base is None:
            print(f"{path}: does not compile")
            continue
        cands = [i for i, l in enumerate(u.lines) if DIRECTIVE.match(l)]
        print(f"== {path}: {sum(1 for v in base.values() if v[0] == 'match')} match, {len(cands)} directives")

        def one(i):
            lines = list(u.lines)
            lines[i] = flip(lines[i])
            return i, u.build(lines, f"l{i}")

        good = []
        errs = []
        with cf.ThreadPoolExecutor(a.j) as ex:
            for i, var in ex.map(one, cands):
                if var is None:
                    print(f"  {i + 1}: {u.lines[i].strip()}  -> compile error")
                    errs.append(i)
                    continue
                gain, lose = summary(base, var)
                if gain or lose:
                    gb = sum(s for _, s in gain)
                    lb = sum(s for _, s in lose)
                    print(f"  {i + 1}: {u.lines[i].strip()}  +{len(gain)} ({gb} B) -{len(lose)} ({lb} B)")
                    for k, s in gain:
                        print(f"      + {k} {s}")
                    for k, s in lose:
                        print(f"      - {k} {s}")
                    if gain and not lose:
                        good.append(i)
        if a.greedy:
            search(u, base, cands, good, errs)


def function_groups(lines, cands):
    """The directives of each function (from a few lines before its definition to its closing
    brace in column 0), for functions with two or more: flipped together."""
    groups = []
    start = None
    for k, l in enumerate(lines):
        if start is None and re.match(r"^[A-Za-z_].*\(", l) and not l.rstrip().endswith(";"):
            start = k
        elif start is not None and l.startswith("}"):
            g = tuple(i for i in cands if start - 4 <= i <= k)
            if len(g) > 1:
                groups.append(g)
            start = None
    return groups


def search(u, base, cands, good, errs):
    """From the flips that only gain, add each other flip (and then all the rest at once) while
    the gain grows with nothing lost; prints `SET unit lines` for the best set."""

    def score(sel):
        lines = list(u.lines)
        for i in sel:
            lines[i] = flip(lines[i])
        var = u.build(lines, "s" + "_".join(map(str, sorted(sel)))[:40])
        if var is None:
            return None
        gain, lose = summary(base, var)
        return sum(s for _, s in gain), lose

    best = set(good)
    r = score(best) if best else (0, [])
    best_gain = r[0] if r and not r[1] else 0
    if r is None or r[1]:
        best, best_gain = set(), 0
    rest = [i for i in cands if i not in best]
    # directives that only compile together (a case moved from one place to another): pairs of
    # the ones that fail alone, near each other
    pairs = [(i, j) for i in errs for j in cands if j != i and abs(i - j) < 80 and (j not in errs or j > i)]
    trial = rest + pairs + function_groups(u.lines, cands) + ["all"]
    for c in trial:
        sel = best | (set(rest) if c == "all" else set(c) if isinstance(c, tuple) else {c})
        r = score(sel)
        if r and not r[1] and r[0] > best_gain:
            best, best_gain = sel, r[0]
    if best_gain:
        print(f"  SET {u.path} {','.join(str(i + 1) for i in sorted(best))} gain {best_gain}")


if __name__ == "__main__":
    main()
