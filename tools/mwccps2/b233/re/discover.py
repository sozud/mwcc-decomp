#!/usr/bin/env python3
"""Place functions of ours by their bytes: each one 2.3.3 has exactly once.

    discover.py [--write] [--min N]

Run after `tools/exact/exact.py b233` (it reads build/exact/b233/obj). Every function of ours that
does not match where the name sources put it (or that they do not place) is searched for in
2.3.3's .text with its relocation slots masked; one that occurs exactly once, at the start of a
function of functions.csv, and is at least --min bytes long (default 16: short bodies recur) is
placed there. Prints the placements, and with --write records them in symbols.derived.txt (a
name already there is moved). exact.py's relocation check still has to pass for a match.
"""

import argparse
import collections
import csv
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import derive  # noqa: E402
from match import c_name, functions_of, pattern  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--min", type=int, default=16)
    a = ap.parse_args()
    cfg, objects, pe, functions, res, symbols = derive.load()
    text, lo = derive.text_of(pe)
    starts = {s for s, _, _ in functions}
    rows = csv.DictReader(open(os.path.join(derive.REPO, "build", "exact", "b233", "match.csv")))
    matched_at = {int(r["address"], 16) for r in rows if r["status"] == "match"}
    manual = derive.exact.load_symbols(os.path.join(derive.B233, "symbols.manual.txt"))
    found, seen = {}, collections.Counter()
    for o, unit in objects:
        for sym, sec, start, end in functions_of(o):
            name = c_name(sym.name)
            key = f"{unit}/{name}" if sym.cls == 3 else name
            have = symbols.get(key, symbols.get(name))
            if have is None:
                have = res.original_address(name, {})
            if have is not None and have in matched_at:
                continue
            if key in manual or name in manual:
                continue
            s = o.section(sec)
            body = s.data[start:end].rstrip(b"\x90")
            if len(body) < a.min:
                continue
            relocs = [off - start for off, _, _ in s.relocs if start <= off < start + len(body)]
            masked = {r + k for r in relocs for k in range(4)}
            hits = [m.start() + lo for m in pattern(body, masked).finditer(text)]
            hits = [h for h in hits if h in starts]
            if len(hits) != 1 or hits[0] == have:
                continue
            if hits[0] in matched_at:
                continue  # something of ours already matches there
            found[key] = (hits[0], have)
            seen[hits[0]] += 1
    new = {k: v for k, (v, _) in found.items() if seen[v] == 1}
    for k, (v, have) in sorted(found.items(), key=lambda kv: kv[1][0]):
        flag = "" if seen[v] == 1 else "  (shared: skipped)"
        print(f"{k} = {v:#010x}" + (f"  (was {have:#x})" if have is not None else "") + flag)
    print(f"{len(new)} placed", file=sys.stderr)
    if a.write and new:
        path = os.path.join(derive.B233, "symbols.derived.txt")
        lines = open(path).read().splitlines()
        done = set()
        for i, ln in enumerate(lines):
            m = re.match(r"([^\s=]+)\s*=", ln)
            if m and m.group(1) in new:
                lines[i] = f"{m.group(1)} = 0x{new[m.group(1)]:08X}; // re/discover.py"
                done.add(m.group(1))
        lines += [
            f"{k} = 0x{v:08X}; // re/discover.py" for k, v in sorted(new.items(), key=lambda kv: kv[1]) if k not in done
        ]
        open(path, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
