#!/usr/bin/env python3
"""Sort failing cases by the IR optimizer phase where b95 and the native first part ways.

    irclassify.py CASES_FILE [-j 8]

CASES_FILE lists corpus case ids (directory names of build/mwccps2-b95-corpus). For each, the
IR optimizer's per-phase log is written by the original (a copy patched to set IRO_Log) and by
the native (MWCCPS2_IROLOG=2), as irolog.sh does, and the first differing line is located: the
phase header before it is reported, or "IR identical" when the logs agree (the difference is
then in the back end). Prints a count per phase and writes build/b95-irclassify.txt.
"""

import argparse
import collections
import concurrent.futures as cf
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
CORPUS = os.path.join(REPO, "build", "mwccps2-b95-corpus")
PATCHED = os.path.join(REPO, "build", "patch-irolog", "mwccps2.exe")
NATIVE = os.path.join(REPO, "build", "PS2_3_0_1_b95", "native", "x86_64", "mwccps2")
WIBO = os.path.join(REPO, "build", "tools", "wibo")
ONE = os.path.join(REPO, "tools", "mwccps2", "corpus", "one_case.sh")
NORM = [
    (re.compile(r"First ?= ?(\d+), Last ?= ?(\d+)"), r"First=\1, Last=\2"),
    (re.compile(r"^MustReach.*"), "MustReach"),
    (re.compile(r"\(tick \d+\)"), ""),
]


def norm(text):
    out = []
    for line in text.replace("\r", "").splitlines():
        for r, t in NORM:
            line = r.sub(t, line)
        out.append(line)
    return out


def logs_of(case, cc, env):
    out = subprocess.run([ONE, case, *cc], capture_output=True, text=True, env=env).stdout
    work = out.splitlines()[0]
    text = ""
    for root, _, files in os.walk(work):
        for f in files:
            if f.endswith(".log"):
                text += open(os.path.join(root, f), errors="replace").read()
    shutil.rmtree(work, ignore_errors=True)
    return norm(text)


def classify(cid):
    tmp = tempfile.mkdtemp(prefix="irc-")
    try:
        case = os.path.join(tmp, "case")
        shutil.copytree(os.path.join(CORPUS, cid), case)
        src = open(os.path.join(case, "input.c"), errors="replace").read()
        open(os.path.join(case, "input.c"), "w").write("#pragma opt_alwaysdumpopts on\n" + src)
        o = logs_of(case, [WIBO, PATCHED], {})
        n = logs_of(case, [NATIVE], dict(os.environ, MWCCPS2_IROLOG="2"))
        if not o:
            return cid, "no original log"
        phase = "start"
        for a, b in zip(o, n):
            if a.startswith(("Dumping function", "Optimizing function", "Starting function")):
                phase = a.split(" after ")[-1].split(" before ")[-1].strip()
            if a != b:
                return cid, phase
        if len(o) != len(n):
            return cid, "log length"
        return cid, "IR identical"
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cases")
    ap.add_argument("-j", type=int, default=8)
    a = ap.parse_args()
    if not os.path.isfile(PATCHED):
        subprocess.run(
            [
                sys.executable,
                os.path.join(HERE, "patchexe.py"),
                os.path.dirname(PATCHED),
                "0x55ee27=c605906462000190",
                "0x55ee2e=909090909090",
            ],
            check=True,
        )
    ids = open(a.cases).read().split()
    res = {}
    with cf.ThreadPoolExecutor(a.j) as ex:
        for cid, ph in ex.map(classify, ids):
            res[cid] = ph
    out = os.path.join(REPO, "build", "b95-irclassify.txt")
    open(out, "w").write("".join(f"{c} {p}\n" for c, p in sorted(res.items())))
    for p, n in collections.Counter(res.values()).most_common():
        print(f"{n:5d} {p}")


if __name__ == "__main__":
    main()
