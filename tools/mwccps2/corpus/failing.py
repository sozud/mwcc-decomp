#!/usr/bin/env python3
"""List the failing cases of a run_corpus.py log, smallest input first.

failing.py RUN_LOG [--corpus DIR] [--variant V] [-n N]
"""

import argparse
import json
import os
import re

ap = argparse.ArgumentParser()
ap.add_argument("log")
ap.add_argument("--corpus", default="build/mwccps2-b95-corpus")
ap.add_argument("--variant")
ap.add_argument("-n", type=int, default=10)
a = ap.parse_args()
ids = {d[:12]: d for d in os.listdir(a.corpus)}
rows = []
for line in open(a.log):
    m = re.match(r"(\S+)\s+(\w{12}) ", line)
    if m and m.group(2) in ids:
        d = ids[m.group(2)]
        meta = json.load(open(os.path.join(a.corpus, d, "args.json")))
        v = meta.get("variant") or meta.get("target", "?").split(":")[0]
        if a.variant and v != a.variant:
            continue
        rows.append((os.path.getsize(os.path.join(a.corpus, d, "input.c")), d, v, m.group(1), meta.get("target")))
for r in sorted(rows)[: a.n]:
    print(os.path.join(a.corpus, r[1]), r[2], r[3], r[4])
