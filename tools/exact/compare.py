#!/usr/bin/env python3
"""Compare two exact.py runs function by function: fail when a function that matched stops matching.

    compare.py BASE_DIR HEAD_DIR [COMPILER ...]

BASE_DIR and HEAD_DIR are exact.py output directories (build/exact of the base and of the change):
each holds <compiler>/match.csv (name, address, size, status, object). A function is identified by
its address in the original, so a rename is not a change. For every compiler present in both (or
those named), it lists:

  lost    matched in the base and not in the change (a different status, or no longer compared):
          the change breaks a function that was exact, so the exit status is 1
  gained  matched in the change and not in the base

A compiler that only the change has (a new build) is reported and not compared. Exit 0 when nothing
is lost.
"""

import argparse
import csv
import os
import sys


def load(path):
    rows = {}
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            rows[int(r["address"], 16)] = r
    return rows


def matched(rows):
    return {a for a, r in rows.items() if r["status"] == "match"}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("base")
    ap.add_argument("head")
    ap.add_argument("compiler", nargs="*")
    a = ap.parse_args()

    def compilers(d):
        return (
            {c for c in os.listdir(d) if os.path.isfile(os.path.join(d, c, "match.csv"))} if os.path.isdir(d) else set()
        )

    names = a.compiler or sorted(compilers(a.base) | compilers(a.head))
    lost_total = 0
    for c in names:
        bp, hp = os.path.join(a.base, c, "match.csv"), os.path.join(a.head, c, "match.csv")
        if not os.path.isfile(hp):
            print(f"{c}: no result for the change")
            lost_total += 1
            continue
        if not os.path.isfile(bp):
            print(f"{c}: new in the change, {len(matched(load(hp)))} functions exact (not compared)")
            continue
        base, head = load(bp), load(hp)
        mb, mh = matched(base), matched(head)
        lost, gained = sorted(mb - mh), sorted(mh - mb)
        print(f"{c}: {len(mb)} -> {len(mh)} exact functions ({len(gained)} gained, {len(lost)} lost)")
        for addr in lost:
            r = head.get(addr)
            now = f"{r['status']} ({r['name']}, {r['object']})" if r else "not compared"
            print(f"  lost   {addr:08x} {base[addr]['name']} ({base[addr]['object']}): now {now}")
        for addr in gained:
            print(f"  gained {addr:08x} {head[addr]['name']}")
        lost_total += len(lost)
    sys.exit(1 if lost_total else 0)


if __name__ == "__main__":
    main()
