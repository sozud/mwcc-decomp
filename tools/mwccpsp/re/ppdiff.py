#!/usr/bin/env python3
"""Where a function's mwccpsp and mwccps2 b210 source differ after preprocessing.

    ppdiff.py UNIT_PATH FUNCTION [FUNCTION ...]

Preprocesses the unit (-E) with its mwccpsp flags and with its mwccps2 b210 flags and prints a
diff of each function's preprocessed text: for a function whose b210 object is b219's bytes but
whose mwccpsp object is not, this shows the macro or declaration that differs.
"""

import difflib
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def preprocess(cfg, path):
    u = next(u for u in json.load(open(os.path.join(REPO, cfg))) if u["path"] == path)
    compilers = os.path.join(REPO, "build", "mwcc-compilers")
    args = [a.replace("$LIB", os.path.join(compilers, "lib")) for a in u["args"]]
    cmd = [os.path.join(REPO, "build/tools/wibo"), os.path.join(compilers, u["host"], "mwcc.exe")]
    cmd += ["-E", *args, path]
    r = subprocess.run(cmd, cwd=REPO, env=dict(os.environ, MWCIncludes="include/libc"), capture_output=True)
    text = r.stdout.decode("latin1")
    return [l for l in text.replace("\r", "").split("\n") if l.strip() and not l.startswith("#line")]


def body(lines, name):
    for i, l in enumerate(lines):
        if re.search(rf"\b{re.escape(name)}\s*\(", l) and not l.rstrip().endswith(";"):
            j, depth, seen = i, 0, False
            while j < len(lines):
                depth += lines[j].count("{") - lines[j].count("}")
                seen = seen or "{" in lines[j]
                if seen and depth <= 0:
                    return lines[i : j + 1]
                if not seen and lines[j].rstrip().endswith(";"):
                    break
                j += 1
    return None


def main():
    path, names = sys.argv[1], sys.argv[2:]
    psp = preprocess("config/PSP_3_0_1/exact_units.json", path)
    ps2 = preprocess("config/PS2_3_0_1/exact_units.json", path)
    for n in names:
        a, b = body(psp, n.split("/")[-1]), body(ps2, n.split("/")[-1])
        print(f"== {n}: psp {len(a or [])} lines, ps2 {len(b or [])} lines")
        if a and b:
            for l in difflib.unified_diff(a, b, "psp", "ps2", n=1, lineterm=""):
                print(l)


if __name__ == "__main__":
    main()
