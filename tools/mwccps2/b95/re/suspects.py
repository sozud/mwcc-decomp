#!/usr/bin/env python3
"""Rank the functions that could make corpus cases fail, from traces of the native b95.

    suspects.py RUN_LOG [--corpus DIR] [--variant V] [--cases N] [-j 6] [--top 40]

RUN_LOG is a run_corpus.py log of the native b95 (build/PS2_3_0_1_b95/native/x86_64/mwccps2).
Up to N failing and N passing cases (of --variant, if given) are run again with
MWCCPS2_NATIVE_TRACE (src/native/ps2/trace.c: the first call of every function), the addresses
are named with nm, and every function that is not byte for byte b95's (build/b95-status.csv from
status.py: `differs` or `unplaced`, or not ours at all) is scored by how many failing cases ran it
and how many passing ones did. A function every failing case runs and few passing cases do is the
likeliest culprit; functions only failing cases run are listed first.
"""

import argparse
import collections
import concurrent.futures as cf
import csv
import json
import os
import random
import re
import shutil
import subprocess
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
CC = os.path.join(REPO, "build", "PS2_3_0_1_b95", "native", "x86_64", "mwccps2")


def run_traced(case_dir):
    meta = json.load(open(os.path.join(case_dir, "args.json")))
    name = meta.get("input_name", "input.c")
    work = tempfile.mkdtemp(prefix="b95-trace-")
    try:
        root = os.path.join(case_dir, "root")
        if os.path.isdir(root):
            shutil.copytree(root, work, dirs_exist_ok=True)
        src = os.path.join(work, ".in", name)
        os.makedirs(os.path.dirname(src))
        shutil.copyfile(os.path.join(case_dir, "input.c"), src)
        out = os.path.join(work, ".out", "result.o")
        os.makedirs(os.path.dirname(out))
        trace = os.path.join(work, "trace.txt")
        argv = [a.replace("{input}", src).replace("{output}", out) for a in meta["argv"][1:]]
        subprocess.run(
            [CC, *argv], cwd=work, capture_output=True, timeout=300, env=dict(os.environ, MWCCPS2_NATIVE_TRACE=trace)
        )
        return open(trace).read().split() if os.path.exists(trace) else []
    except subprocess.TimeoutExpired:
        return []
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--corpus", default=os.path.join(REPO, "build", "mwccps2-b95-corpus"))
    ap.add_argument("--variant")
    ap.add_argument("--cases", type=int, default=40)
    ap.add_argument("-j", type=int, default=6)
    ap.add_argument("--top", type=int, default=40)
    a = ap.parse_args()
    ids = {d[:12]: d for d in os.listdir(a.corpus) if os.path.isfile(os.path.join(a.corpus, d, "args.json"))}
    failing = set()
    for line in open(a.log):
        m = re.match(r"(\S+)\s+(\w{12}) ", line)
        if m and m.group(2) in ids:
            failing.add(ids[m.group(2)])

    def keep(d):
        if not a.variant:
            return True
        meta = json.load(open(os.path.join(a.corpus, d, "args.json")))
        return (meta.get("variant") or meta.get("target", "").split(":")[0]) == a.variant

    # only cases the run covered: the filter/target of the run is unknown, so take passing cases
    # from the same targets' prefix as the failing ones
    prefixes = {
        json.load(open(os.path.join(a.corpus, d, "args.json"))).get("target", "").split(":")[0] for d in failing
    }
    rnd = random.Random(1)
    fail = [d for d in sorted(failing) if keep(d)]
    rnd.shuffle(fail)
    passing = [
        d
        for d in sorted(ids.values())
        if d not in failing
        and keep(d)
        and json.load(open(os.path.join(a.corpus, d, "args.json"))).get("target", "").split(":")[0] in prefixes
    ]
    rnd.shuffle(passing)
    fail, passing = fail[: a.cases], passing[: a.cases]
    # nm: address -> name
    nm = subprocess.run(["nm", CC], capture_output=True, text=True).stdout
    addr = {}
    anchor = None
    for line in nm.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in "tT":
            name = p[2][1:] if p[2].startswith("_") else p[2]
            addr[int(p[0], 16)] = name
            if name == "__cyg_profile_func_enter":
                anchor = int(p[0], 16)
    status = {}
    for r in csv.DictReader(open(os.path.join(REPO, "build", "b95-status.csv"))):
        status.setdefault(r["name"], set()).add(r["status"])

    def names(trace):
        if not trace or trace[0] != "a":
            return set()
        base = int(trace[1], 16)
        return {addr.get(int(x, 16) - base + anchor, f"?{x}") for x in trace[2:]}

    cnt = {"fail": collections.Counter(), "pass": collections.Counter()}
    with cf.ThreadPoolExecutor(a.j) as ex:
        for kind, cases in (("fail", fail), ("pass", passing)):
            for t in ex.map(lambda d: run_traced(os.path.join(a.corpus, d)), cases):
                cnt[kind].update(names(t))
    nf, np_ = len(fail), len(passing)
    rows = []
    for f, n in cnt["fail"].items():
        st = status.get(f, {"not ours"})
        if st == {"same"}:
            continue
        p = cnt["pass"].get(f, 0)
        rows.append((-(n / max(nf, 1) - p / max(np_, 1)), f, n, p, "/".join(sorted(st))))
    rows.sort()
    print(f"{nf} failing, {np_} passing cases traced")
    for score, f, n, p, st in rows[: a.top]:
        print(f"{-score:5.2f}  fail {n:3d}/{nf}  pass {p:3d}/{np_}  {f}  [{st}]")


if __name__ == "__main__":
    main()
