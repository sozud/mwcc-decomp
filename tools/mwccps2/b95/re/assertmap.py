#!/usr/bin/env python3
"""Find the CError_B95_SHIFT each source function needs, from the bytes, and optionally write it.

    assertmap.py [--write]

assertlines.py compares normalized instructions and names the compiled function; an assert that an
inlined callee brings needs its shift around the callee instead. This works from the raw bytes of
every `differs` function of build/exact/b95/match.csv (exact.py b95 first): a function whose only
differing bytes are the line operands of `push imm32; push <file>` before CError_Internal yields
(our line, b95's line) pairs. Each unit is then preprocessed with CW 8.3 (its exact_units.json
arguments) through a copy of include/ whose CError_ASSERT/CError_FATAL also pass __LINE__, which
gives the source line of every assert value; the enclosing definition (the nearest line above it
that starts a function in column 0) is the function to shift. Prints `UNIT FUNC LINE [deltas]`
(MIXED when its asserts disagree). With --write, each function with one delta gets
`#undef/#define CError_B95_SHIFT` before its definition and the reset after its closing brace (an
existing shift there is adjusted). Check the result with exact.py and compare.py: an assert in a
header, or a definition under #if, needs placing by hand.
"""

import argparse
import collections
import csv
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
from coff import Object  # noqa: E402
from match import c_name, functions_of  # noqa: E402
from pe import PE  # noqa: E402

EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
OUT = os.path.join(REPO, "build", "exact", "b95")
UNITS = os.path.join(REPO, "config", "PS2_3_0_1b95", "native", "exact_units.json")
MACRO = "CError_Internal(CError_FILE, CError_PS2_LINE((line) + CError_LINE_SHIFT))"


def assert_pairs():
    """{object: [(function, {(ours, b95)})]} for functions that differ only in assert lines."""
    pe = PE(EXE)
    rows = [r for r in csv.DictReader(open(os.path.join(OUT, "match.csv"))) if r["status"] == "differs"]
    byobj = collections.defaultdict(dict)
    for r in rows:
        byobj[r["object"]][r["name"].split("/")[-1]] = int(r["address"], 16)
    out = collections.defaultdict(list)
    for ob, want in sorted(byobj.items()):
        o = Object(os.path.join(OUT, "obj", ob))
        for s, sec, start, end in functions_of(o):
            n = c_name(s.name)
            if n not in want:
                continue
            sc = o.section(sec)
            d = sc.data[start:end]
            masked = set()
            for off, _, _ in sc.relocs:
                if start <= off < end:
                    masked.update(range(off - start, off - start + 4))
            t = pe.read(want[n], len(d))
            diffs = [i for i in range(len(d)) if i not in masked and d[i] != t[i]]
            if not diffs:
                continue
            pairs = set()
            for i in diffs:
                p = next(
                    (
                        p
                        for p in range(max(i - 4, 0), i)
                        if d[p] == 0x68 and t[p] == 0x68 and p + 6 < len(d) and d[p + 5] == 0x68 and p + 6 in masked
                    ),
                    None,
                )
                if p is None:
                    break
                pairs.add((struct.unpack_from("<i", d, p + 1)[0], struct.unpack_from("<i", t, p + 1)[0]))
            else:
                out[ob].append((n, pairs))
    return out


def owner(src, line):
    """The function whose definition encloses a source line, and its definition's line."""
    for i in range(line - 1, -1, -1):
        s = src[i]
        if s and s[0] not in " \t#/}" and "(" in s and not s.rstrip().endswith(";"):
            m = re.search(r"(\w+)\s*\(", s)
            if m:
                return m.group(1), i + 1
    return None, 0


def write_shift(path, line, fn, d):
    lines = open(path).read().split("\n")
    i = line - 1
    if not re.search(r"\b" + fn + r"\s*\(", lines[i]):
        print(f"skipped {path} {fn}: not at line {line}")
        return
    end = next(j for j in range(i, len(lines)) if lines[j] == "}")
    if i >= 2 and lines[i - 2] == "#undef CError_B95_SHIFT" and lines[i - 1].startswith("#define CError_B95_SHIFT"):
        old = int(re.match(r"#define CError_B95_SHIFT (-?\d+)", lines[i - 1]).group(1))
        lines[i - 1] = f"#define CError_B95_SHIFT {old + d} // b95 asserts"
    else:
        lines[end + 1 : end + 1] = ["#undef CError_B95_SHIFT", "#define CError_B95_SHIFT 0"]
        lines[i:i] = ["#undef CError_B95_SHIFT", f"#define CError_B95_SHIFT {d} // b95 asserts"]
    open(path, "w").write("\n".join(lines))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true")
    ap.add_argument(
        "--compilers", default=os.environ.get("MWCC_COMPILERS", os.path.join(REPO, "build", "mwcc-compilers"))
    )
    a = ap.parse_args()
    units = {u["path"].replace("/", "_") + ".obj": u for u in json.load(open(UNITS))}
    wibo = os.environ.get("WIBO", os.path.join(REPO, "build", "tools", "wibo"))
    tmp = tempfile.mkdtemp()
    try:
        inc = os.path.join(tmp, "include")
        shutil.copytree(os.path.join(REPO, "include"), inc)
        h = os.path.join(inc, "compiler", "CError.h")
        text = open(h).read()
        if MACRO not in text:
            sys.exit("CError.h changed: the assert macro was not found")
        open(h, "w").write(text.replace(MACRO, MACRO[:-1] + ", __LINE__)"))
        todo = []
        for ob, fns in assert_pairs().items():
            u = units[ob]
            args = [f"-I{inc}" if x == "-Iinclude" else x for x in u["args"]]
            env = dict(os.environ, MWCIncludes=os.path.join(inc, "libc"))
            cmd = [wibo, os.path.join(a.compilers, "cw83", "mwcc.exe"), "-E", *args, u["path"]]
            pp = subprocess.run(cmd, cwd=REPO, capture_output=True, env=env).stdout.decode("latin1")
            lines_of = collections.defaultdict(set)
            for m in re.finditer(r"CError_Internal\(\"[^\"]*\",\s*([-+()\d\s]*?),\s*(\d+)\)\s*;", pp):
                try:
                    lines_of[eval(m.group(1))].add(int(m.group(2)))
                except SyntaxError:
                    continue
            src = open(os.path.join(REPO, u["path"])).read().split("\n")
            per = collections.defaultdict(set)
            for fn, pairs in fns:
                for ours, b95 in sorted(pairs):
                    if not lines_of.get(ours):
                        print(f"?? {u['path']} {fn}: no source line for {ours} (b95 {b95})")
                    for line in lines_of.get(ours, ()):
                        per[owner(src, line)].add(b95 - ours)
            for (fn, line), ds in sorted(per.items(), key=lambda x: -x[0][1]):
                if fn is None:
                    continue
                print(f"{u['path']} {fn} {line} {sorted(ds)}{' MIXED' if len(ds) > 1 else ''}")
                if len(ds) == 1:
                    todo.append((u["path"], line, fn, next(iter(ds))))
    finally:
        shutil.rmtree(tmp)
    if a.write:
        for path, line, fn, d in todo:  # bottom up within each file
            write_shift(os.path.join(REPO, path), line, fn, d)
        print(f"{len(todo)} shifts written")


if __name__ == "__main__":
    main()
