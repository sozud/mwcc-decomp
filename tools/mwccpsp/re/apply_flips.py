#!/usr/bin/env python3
"""Make the `#if MWCCPS2` directives flips.py chose true for mwccpsp b219 too.

    grep -h SET build/flips_*.txt | apply_flips.py

Each `SET UNIT L1,L2,...` line names directive lines (1-based) of UNIT; each bare MWCCPS2 in them
becomes `(MWCCPS2 || MWCCPSP_BUILD >= 192)` (`MWCCPS2 || MWCCPSP_BUILD >= 192` for a whole `#if MWCCPS2`), which
leaves every PS2 build as it was (MWCCPSP_BUILD is undefined there: include/version.h). Lines
that test MWCCPS2_BUILD (0 for mwccpsp, where flips.py tried 210) are listed, not changed.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def rewrite(line):
    m = re.match(r"^(\s*#\s*)(if|elif)(\s+)(!?)MWCCPS2(\s*(?://.*|/\*.*)?)$", line)
    if m:
        pre, kw, sp, neg, tail = m.groups()
        cond = "!MWCCPS2 && MWCCPSP_BUILD < 192" if neg else "MWCCPS2 || MWCCPSP_BUILD >= 192"
        return f"{pre}{kw}{sp}{cond}{tail}"
    m = re.match(r"^(\s*#\s*)(ifdef|ifndef)\s+MWCCPS2(\s*(?://.*)?)$", line)
    if m:
        pre, kw, tail = m.groups()
        cond = (
            "defined(MWCCPS2) || MWCCPSP_BUILD >= 192" if kw == "ifdef" else "!defined(MWCCPS2) && MWCCPSP_BUILD < 192"
        )
        return f"{pre}if {cond}{tail}"
    line = re.sub(r"defined\s*\(\s*MWCCPS2\s*\)\s*&&\s*MWCCPS2\b", "@PS2@", line)
    line = re.sub(r"defined\s*\(\s*MWCCPS2\s*\)", "@DEF@", line)
    line = re.sub(r"\bMWCCPS2\b", "@PS2@", line)
    line = line.replace("@PS2@", "(MWCCPS2 || MWCCPSP_BUILD >= 192)")
    return line.replace("@DEF@", "(defined(MWCCPS2) || MWCCPSP_BUILD >= 192)")


def main():
    for l in sys.stdin:
        m = re.search(r"SET (\S+) ([\d,]+)", l)
        if not m:
            continue
        path = os.path.join(REPO, m.group(1))
        lines = open(path, encoding="latin1").read().split("\n")
        for n in sorted(map(int, m.group(2).split(",")), reverse=True):
            old = lines[n - 1]
            if "MWCCPS2_BUILD" in old:
                print(f"{m.group(1)}:{n}: tests MWCCPS2_BUILD, left: {old.strip()}")
                continue
            new = [rewrite(old)]
            c = re.match(r"^(.*?\S)\s+(//.*)$", new[0])
            if len(new[0]) > 100 and c:
                new = [c.group(2), c.group(1)]  # the comment above the longer directive
            lines[n - 1 : n] = new
            print(f"{m.group(1)}:{n}: {old.strip()}  ->  {' / '.join(x.strip() for x in new)}")
        open(path, "w", encoding="latin1").write("\n".join(lines))


if __name__ == "__main__":
    main()
