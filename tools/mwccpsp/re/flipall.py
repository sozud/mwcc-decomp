#!/usr/bin/env python3
"""flipall.py FILE[:L1,L2] ... : flip every (or the listed) MWCCPS2 directive of these files in
place (keep a backup first)."""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__))))
import flips  # noqa: E402

for spec in sys.argv[1:]:
    p, _, only = spec.partition(":")
    lines = open(p, encoding="latin1").read().split("\n")
    sel = {int(x) - 1 for x in only.split(",")} if only else None
    lines = [
        flips.flip(l) if flips.DIRECTIVE.match(l) and (sel is None or i in sel) else l for i, l in enumerate(lines)
    ]
    open(p, "w", encoding="latin1").write("\n".join(lines))
