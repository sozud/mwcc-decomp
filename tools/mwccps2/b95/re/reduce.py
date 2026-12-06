#!/usr/bin/env python3
"""Shrink a failing corpus case's input while the native still differs from the original b95.

    reduce.py CASE_DIR [--out reduced.c] [--rounds 3]

A candidate input is kept when the original compiles it (under wibo, as the corpus was
captured: an empty environment) and the native, with the original's operand residue replayed
(tools/mwccps2/b95/residue: recorder.py's copy records it; MWCCPS2_B119_RESIDUE), gives a
different object: so a reduction never lands on a case that differs only because of b95's
undefined behaviour. Chunks of top-level declarations are removed first (ddmin over the
declarations a brace-depth scan finds), then single lines. The case's headers are used as they
are. Writes the smallest input found to --out. --file shrinks another file of the case instead
(a header or a source the input includes, by its path in the case directory).
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "b95", "residue"))
from replay import setup  # noqa: E402

WIBO = os.path.join(REPO, "build", "tools", "wibo")
RECORDER = os.path.join(REPO, "build", "b95-recorder", "mwccps2.exe")
NATIVE = os.path.join(REPO, "build", "PS2_3_0_1_b95", "native", "x86_64", "mwccps2")


def differs(case_dir, text, rel="input.c"):
    tmp = tempfile.mkdtemp(prefix="b95-reduce-")
    try:
        case = os.path.join(tmp, "case")
        shutil.copytree(case_dir, case, ignore=shutil.ignore_patterns("expected.*"))
        open(os.path.join(case, rel), "w").write(text)
        work = os.path.join(tmp, "w")
        os.makedirs(work)
        args = setup(case, work)
        out = os.path.join(work, ".out", "r.o")
        p = subprocess.run([WIBO, RECORDER, *args], cwd=work, capture_output=True, env={}, timeout=300)
        if not os.path.isfile(out):
            return False
        orig = open(out, "rb").read()
        seq = [
            f"{int(m.group(1), 16) & 0xFF:x} {(int(m.group(1), 16) >> 8) & 0xFF:x} {(int(m.group(1), 16) >> 16) & 0xFFFF:x}"
            for m in re.finditer(rb"@R([0-9a-f]+)", p.stdout)
        ]
        seqf = os.path.join(tmp, "r.seq")
        open(seqf, "w").write("\n".join(seq) + "\n")
        os.remove(out)
        subprocess.run(
            [NATIVE, *args], cwd=work, capture_output=True, timeout=300, env=dict(os.environ, MWCCPS2_B119_RESIDUE=seqf)
        )
        return os.path.isfile(out) and open(out, "rb").read() != orig
    except subprocess.TimeoutExpired:
        return False
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def toplevel(text):
    """Top-level chunks: split after a line that brings the brace depth back to zero."""
    chunks, cur, depth = [], [], 0
    for line in text.splitlines(keepends=True):
        cur.append(line)
        depth += line.count("{") - line.count("}")
        if depth <= 0 and (line.rstrip().endswith(("}", ";")) or not line.strip()):
            chunks.append("".join(cur))
            cur, depth = [], 0
    if cur:
        chunks.append("".join(cur))
    return chunks


def ddmin(items, test):
    n = 2
    while len(items) >= 2:
        size = max(1, len(items) // n)
        reduced = False
        for i in range(0, len(items), size):
            cand = items[:i] + items[i + size :]
            if cand and test(cand):
                items = cand
                n = max(n - 1, 2)
                reduced = True
                print(f"  {len(items)} left", flush=True)
                break
        if not reduced:
            if size == 1:
                break
            n = min(n * 2, len(items))
    return items


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("case")
    ap.add_argument("--out", default="reduced.c")
    ap.add_argument("--rounds", type=int, default=2)
    ap.add_argument("--file", default="input.c", help="the file of the case to shrink (e.g. root/src/x.c)")
    a = ap.parse_args()
    if not os.path.isfile(RECORDER):
        subprocess.run(
            [
                sys.executable,
                os.path.join(REPO, "tools", "mwccps2", "b95", "residue", "recorder.py"),
                os.path.dirname(RECORDER),
            ],
            check=True,
        )
    rel = a.file
    text = open(os.path.join(a.case, rel), errors="replace").read()
    if not differs(a.case, text, rel):
        sys.exit("the case does not differ (or differs only through the residue)")
    for _ in range(a.rounds):
        chunks = ddmin(toplevel(text), lambda c: differs(a.case, "".join(c), rel))
        text = "".join(chunks)
        lines = ddmin(text.splitlines(keepends=True), lambda c: differs(a.case, "".join(c), rel))
        text = "".join(lines)
        open(a.out, "w").write(text)
    print(f"{len(text.splitlines())} lines -> {a.out}")


if __name__ == "__main__":
    main()
