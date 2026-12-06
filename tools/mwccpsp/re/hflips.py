#!/usr/bin/env python3
"""flips.py for headers: each `#if MWCCPS2` directive of a header, made true for mwccpsp, over
every unit that includes the header (directly or through others).

    hflips.py [-j 3] HEADER[:LINE] ...
"""

import argparse
import concurrent.futures as cf
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import flips  # noqa: E402
import pspre  # noqa: E402

INC = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def includes(path, cache):
    if path in cache:
        return cache[path]
    cache[path] = set()
    out = set()
    try:
        text = open(os.path.join(REPO, path), encoding="latin1").read()
    except OSError:
        return out
    for inc in INC.findall(text):
        for base in (os.path.dirname(path), "include", "include/libc"):
            p = os.path.normpath(os.path.join(base, inc))
            if os.path.isfile(os.path.join(REPO, p)):
                out.add(p)
                out |= includes(p, cache)
                break
    cache[path] = out
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("headers", nargs="+")
    ap.add_argument("-j", type=int, default=3)
    a = ap.parse_args()
    p = pspre.Psp()
    units = [u["path"] for u in json.load(open(os.path.join(REPO, pspre.CFG["units"])))]
    cache = {}
    users = {u: includes(u, cache) for u in units}
    bases = {}
    for spec in a.headers:
        h, _, only = spec.partition(":")
        lines = open(os.path.join(REPO, h), encoding="latin1").read().split("\n")
        affected = [u for u in units if h in users[u]]
        objs = {u: flips.Unit(p, u) for u in affected}
        with cf.ThreadPoolExecutor(a.j) as ex:
            for u, r in zip(affected, ex.map(lambda u: bases.get(u) or objs[u].build(objs[u].lines, "base"), affected)):
                bases[u] = r
        cands = [i for i, l in enumerate(lines) if flips.DIRECTIVE.match(l)]
        if only:
            cands = [int(x) - 1 for x in only.split(",")]
        print(f"== {h}: {len(affected)} units, {len(cands)} directives", flush=True)
        for i in cands:
            new = list(lines)
            new[i] = flips.flip(new[i])
            shutil.copy(os.path.join(REPO, h), os.path.join(REPO, h + ".orig_hflip"))
            try:
                open(os.path.join(REPO, h), "w", encoding="latin1").write("\n".join(new))
                with cf.ThreadPoolExecutor(a.j) as ex:
                    res = list(ex.map(lambda u: objs[u].build(objs[u].lines, "h"), affected))
            finally:
                shutil.move(os.path.join(REPO, h + ".orig_hflip"), os.path.join(REPO, h))
            gains, loses, errs = [], [], 0
            for u, var in zip(affected, res):
                if var is None or bases[u] is None:
                    errs += 1
                    continue
                g, lo = flips.summary(bases[u], var)
                gains += g
                loses += lo
            print(
                f"  {i + 1}: {lines[i].strip()}  +{len(gains)} ({sum(s for _, s in gains)} B)"
                f" -{len(loses)} ({sum(s for _, s in loses)} B) errors {errs}",
                flush=True,
            )
            for k, s in loses[:10]:
                print(f"      - {k} {s}")


if __name__ == "__main__":
    main()
