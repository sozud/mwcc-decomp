#!/usr/bin/env python3
"""Does the original b95's own output for a case change with its environment?

    envcheck.py CASE_ID... | --from FILE [--status STATUS]

Runs the unmodified original under wibo on each case twice from the same directory layout: once
with an empty environment (as the corpus was captured) and once with one extra 7-byte variable
(X=abcdefg). A case whose two objects differ depends on the original's stack/heap residue, which
moves with the environment: the native cannot reproduce it deterministically. Prints
`id same|differs|empty-env-differs-from-expected`.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, HERE)
from replay import setup  # noqa: E402

CORPUS = os.path.join(REPO, "build", "mwccps2-b95-corpus")
EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
WIBO = os.path.join(REPO, "build", "tools", "wibo")


def run(case_dir, env):
    work = tempfile.mkdtemp(prefix="b95-env-")
    try:
        args = setup(case_dir, work)
        subprocess.run([WIBO, EXE, *args], cwd=work, capture_output=True, env=env, timeout=400)
        out = os.path.join(work, ".out", "r.o")
        return open(out, "rb").read() if os.path.isfile(out) else None
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ids", nargs="*")
    ap.add_argument("--from", dest="src")
    ap.add_argument("--status", default="orig-differs")
    a = ap.parse_args()
    ids = list(a.ids)
    if a.src:
        ids += [line.split()[1] for line in open(a.src) if line.startswith(a.status + " ")]
    import concurrent.futures as cf

    def one(cid):
        d = os.path.join(CORPUS, cid)
        exp = open(os.path.join(d, "expected.o"), "rb").read()
        o1 = run(d, {})
        o2 = run(d, {"X": "abcdefg"})
        if o1 != exp:
            return cid, "empty-env-differs-from-expected" if o2 != exp else "env-x-matches-expected"
        return cid, "same" if o1 == o2 else "differs"

    with cf.ThreadPoolExecutor(8) as ex:
        for cid, st in ex.map(one, ids):
            print(cid, st, flush=True)


if __name__ == "__main__":
    main()
