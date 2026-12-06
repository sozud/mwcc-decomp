#!/usr/bin/env python3
"""Per unit: flip all of its remaining MWCCPS2 directives at once, judged by a full exact run.

unitall.py flip            flip every unit in place (backups in build/unitall/)
unitall.py judge BASE.csv  per object: gained/lost bytes against BASE (exact.py's match.csv)
unitall.py restore UNIT..  put these units back
"""

import collections
import csv
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, HERE)
import flips  # noqa: E402

BK = os.path.join(REPO, "build", "unitall")


def units():
    return [u["path"] for u in json.load(open(os.path.join(REPO, "config/PSP_3_0_1/exact_units.json")))]


def main():
    cmd = sys.argv[1]
    if cmd == "flip":
        os.makedirs(BK, exist_ok=True)
        for p in units():
            lines = open(os.path.join(REPO, p), encoding="latin1").read().split("\n")
            sel = [i + 1 for i, l in enumerate(lines) if flips.DIRECTIVE.match(l)]
            if not sel:
                continue
            shutil.copy(os.path.join(REPO, p), os.path.join(BK, p.replace("/", "_")))
            new = [flips.flip(l) if flips.DIRECTIVE.match(l) else l for l in lines]
            open(os.path.join(REPO, p), "w", encoding="latin1").write("\n".join(new))
            print(f"SET {p} {','.join(map(str, sel))}")
    elif cmd == "fixup":
        import re

        import pspre

        p = pspre.Psp()
        for path in sys.argv[2:]:
            orig = open(os.path.join(BK, path.replace("/", "_")), encoding="latin1").read().split("\n")
            cands = [i for i, l in enumerate(orig) if flips.DIRECTIVE.match(l)]
            on = set(cands)
            u = flips.Unit(p, path)
            for _ in range(len(cands) + 1):
                lines = [flips.flip(l) if i in on else l for i, l in enumerate(orig)]
                if u.build(lines, "fix") is not None:
                    break
                m = re.search(r"#\s+(\d+):", u.err)
                line = int(m.group(1)) - 1 if m else len(orig)
                above = [i for i in on if i <= line]
                if not above:
                    on = set()
                    break
                on.discard(max(above))
            else:
                on = set()
            new = [flips.flip(l) if i in on else l for i, l in enumerate(orig)]
            open(os.path.join(REPO, path), "w", encoding="latin1").write("\n".join(new))
            print(f"SET {path} {','.join(str(i + 1) for i in sorted(on))}" if on else f"# {path}: none", flush=True)
    elif cmd == "restore":
        for p in sys.argv[2:]:
            shutil.copy(os.path.join(BK, p.replace("/", "_")), os.path.join(REPO, p))
    elif cmd == "judge":
        base = {(r["name"], r["address"]): r for r in csv.DictReader(open(sys.argv[2]))}
        new = {
            (r["name"], r["address"]): r
            for r in csv.DictReader(open(os.path.join(REPO, "build/exact/mwccpsp/match.csv")))
        }
        g, l = collections.Counter(), collections.Counter()
        for k in set(base) | set(new):
            a, b = base.get(k, {}).get("status"), new.get(k, {}).get("status")
            if (a == "match") != (b == "match"):
                r = base.get(k) or new.get(k)
                (g if b == "match" else l)[r["object"]] += int(r["size"])
        for o in sorted(set(g) | set(l), key=lambda o: -(g[o] - l[o])):
            print(f"{g[o]:6d} {l[o]:6d} {o}")


if __name__ == "__main__":
    main()
