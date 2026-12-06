#!/usr/bin/env python3
"""Choose each unit's inlining option for b95 by the bytes it reproduces.

    flagsearch.py [-j 8] [--write]

b95's build options per unit are not known; b119's unit list uses `-inline auto,deferred`. For
every unit of config/PS2_3_0_1b95/native/exact_units.json this compiles it with CW 8.3 under each
of the -inline settings below and counts the bytes of its functions that equal the original's at
their mapped address (relocation slots masked, as discover.py compares). With --write the best
setting (the current one on a tie) goes into exact_units.json. Prints the gain per unit.
"""

import argparse
import concurrent.futures as cf
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import fn  # noqa: E402
from coff import Object  # noqa: E402
from match import c_name, functions_of  # noqa: E402

UNITS = os.path.join(REPO, "config", "PS2_3_0_1b95", "native", "exact_units.json")
CC = os.path.join(REPO, "build", "mwcc-compilers", "cw83", "mwcc.exe")
WIBO = os.path.join(REPO, "build", "tools", "wibo")
VARIANTS = ["auto,deferred", "auto", "smart", "deferred", "off", "all"]


def score(unit, args, build):
    tmp = tempfile.mkdtemp(prefix="b95-flags-")
    obj = os.path.join(tmp, "u.obj")
    try:
        subprocess.run(
            [WIBO, CC, "-c", *args, unit["path"], "-o", obj],
            cwd=REPO,
            capture_output=True,
            env=dict(os.environ, MWCIncludes="include/libc"),
            timeout=600,
        )
        if not os.path.isfile(obj):
            return None
        o = Object(obj)
        base = os.path.basename(unit["path"])
        got = 0
        for s, sec, st, en in functions_of(o):
            name = c_name(s.name)
            ad = build.syms.get(f"{base}/{name}") if s.cls == 3 else None
            ad = ad if ad is not None else build.syms.get(name)
            if ad is None:
                continue
            sc = o.section(sec)
            mine = bytearray(sc.data[st:en])
            try:
                theirs = bytearray(build.pe.read(ad, en - st))
            except Exception:
                continue
            for off, si, typ in sc.relocs:
                if st <= off < en:
                    mine[off - st : off - st + 4] = b"\0\0\0\0"
                    theirs[off - st : off - st + 4] = b"\0\0\0\0"
            if mine == theirs:
                got += en - st
        return got
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-j", type=int, default=8)
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    build = fn.Build("b95")
    units = json.load(open(UNITS))

    def best(u):
        args = u["args"]
        if "-inline" not in args:
            return u, None, {}
        i = args.index("-inline")
        scores = {}
        for v in VARIANTS:
            t = list(args)
            t[i + 1] = v
            scores[v] = score(u, t, build)
        return u, args[i + 1], scores

    total = 0
    with cf.ThreadPoolExecutor(a.j) as ex:
        for u, cur, scores in ex.map(best, units):
            if not scores or scores.get(cur) is None:
                continue
            win = max((v for v in VARIANTS if scores[v] is not None), key=lambda v: (scores[v], v == cur))
            gain = scores[win] - scores[cur]
            if gain > 0:
                total += gain
                print(f"{u['path']}: {cur} {scores[cur]} -> {win} {scores[win]} (+{gain})", flush=True)
                u["args"][u["args"].index("-inline") + 1] = win
    print(f"total +{total} bytes")
    if a.write:
        json.dump(units, open(UNITS, "w"), indent=1)
        open(UNITS, "a").write("\n")


if __name__ == "__main__":
    main()
