#!/usr/bin/env python3
"""Summarise a run_corpus.py log by case variant and status.

by_variant.py RUN_LOG [--corpus DIR] [--total]
"""

import argparse
import collections
import json
import os
import re

ap = argparse.ArgumentParser()
ap.add_argument("log")
ap.add_argument("--corpus", default="build/mwccps2-b95-corpus")
a = ap.parse_args()
ids = {d[:12]: d for d in os.listdir(a.corpus)}
total = collections.Counter()
for d in os.listdir(a.corpus):
    p = os.path.join(a.corpus, d, "args.json")
    if os.path.isfile(p):
        m = json.load(open(p))
        total[m.get("variant") or m.get("target", "?").split(":")[0]] += 1
bad = collections.Counter()
for line in open(a.log):
    m = re.match(r"(\S+)\s+(\w{12}) ", line)
    if m and m.group(2) in ids:
        meta = json.load(open(os.path.join(a.corpus, ids[m.group(2)], "args.json")))
        bad[(meta.get("variant") or meta.get("target", "?").split(":")[0], m.group(1))] += 1
for v in sorted(total):
    fails = {s: n for (vv, s), n in bad.items() if vv == v}
    print(
        f"{v:14s} {total[v] - sum(fails.values())}/{total[v]} identical  "
        + " ".join(f"{s}={n}" for s, n in sorted(fails.items()))
    )
