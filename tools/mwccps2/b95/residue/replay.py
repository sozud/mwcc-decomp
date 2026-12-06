#!/usr/bin/env python3
"""Which failing corpus cases fail only because of b95's operand residue.

    replay.py RUN_LOG [--corpus DIR] [--native PATH] [-j N] [--out FILE]
    replay.py --case CASE_DIR        one case, with the native's object diffed against expected.o

b95's func_004C3C60 (0x4CDDA0), like b119's, builds a memory operand (kind 4, 0x4CDDBF) or an
immediate (kind 3, 0x4CDDF4) without writing its class byte and flags word: they are whatever an
earlier call left on the stack (often the high half of a heap pointer, so they move with the
heap), and copypropagatestouse tests flags & 8. The native takes a constant (VReg.c,
mwcc_ub_fill) and replays a recorded sequence when MWCCPS2_B119_RESIDUE names one.

For every failing case of RUN_LOG (a run_corpus.py log of the native) this runs a copy of the
original that records the residue at both places without disturbing it (recorder.py) the way the
corpus was captured (empty environment), checks that its object is still the expected one, turns the residue into "kind rclass flags" lines and runs the native with them replayed.
A case whose object then matches depends on nothing but the residue: it is listed (id, target)
in --out (default tools/mwccps2/b95/corpus-ub.txt's candidates, build/b95-residue-only.txt).
"""

import argparse
import concurrent.futures as cf
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
WIBO = os.environ.get("WIBO", os.path.join(REPO, "build", "tools", "wibo"))
HOOKED = os.path.join(REPO, "build", "b95-recorder")
NATIVE = os.path.join(REPO, "build", "PS2_3_0_1_b95", "native", "x86_64", "mwccps2")


def make_hooked():
    if os.path.isfile(os.path.join(HOOKED, "mwccps2.exe")):
        return
    subprocess.run([sys.executable, os.path.join(HERE, "recorder.py"), HOOKED], check=True)


def setup(case_dir, work):
    meta = json.load(open(os.path.join(case_dir, "args.json")))
    name = meta.get("input_name", "input.c")
    root = os.path.join(case_dir, "root")
    if os.path.isdir(root):
        shutil.copytree(root, work, dirs_exist_ok=True)
    for d in (".in", ".out"):
        os.makedirs(os.path.join(work, d), exist_ok=True)
    shutil.copyfile(os.path.join(case_dir, "input.c"), os.path.join(work, ".in", name))
    args = [
        a.replace("{input}", os.path.join(work, ".in", name)).replace("{output}", os.path.join(work, ".out", "r.o"))
        for a in meta["argv"][1:]
    ]
    for i, a in enumerate(args):
        d = a[2:] if a.startswith("-I") else (args[i + 1] if a == "-i" and i + 1 < len(args) else None)
        if d and not os.path.isabs(d):
            os.makedirs(os.path.join(work, d), exist_ok=True)
    return args


def one(case_dir, native, keep=None):
    expected = open(os.path.join(case_dir, "expected.o"), "rb").read()
    work = tempfile.mkdtemp(prefix="b95-resid-")
    try:
        args = setup(case_dir, work)
        p = subprocess.run(
            [WIBO, os.path.join(HOOKED, "mwccps2.exe"), *args], cwd=work, capture_output=True, env={}, timeout=400
        )
        out = os.path.join(work, ".out", "r.o")
        if not os.path.isfile(out) or open(out, "rb").read() != expected:
            return "orig-differs", 0
        seq = []
        for m in re.finditer(rb"@R([0-9a-f]+)", p.stdout):
            w = int(m.group(1), 16)
            # the dword at the operand: the kind (recorder.py puts it in the low byte), the class
            # byte and the flags word
            seq.append(f"{w & 0xFF:x} {(w >> 8) & 0xFF:x} {(w >> 16) & 0xFFFF:x}")
        seqf = os.path.join(work, "resid.seq")
        open(seqf, "w").write("\n".join(seq) + "\n")
        os.remove(out)
        subprocess.run(
            [native, *args], cwd=work, capture_output=True, timeout=400, env=dict(os.environ, MWCCPS2_B119_RESIDUE=seqf)
        )
        if keep:
            shutil.copyfile(out, keep) if os.path.isfile(out) else None
        if os.path.isfile(out) and open(out, "rb").read() == expected:
            return "residue-only", len(seq)
        return "still-fails", len(seq)
    except subprocess.TimeoutExpired:
        return "timeout", 0
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log", nargs="?")
    ap.add_argument("--case", help="one case: replay its residue, keep the native's object, diff it")
    ap.add_argument("--corpus", default=os.path.join(REPO, "build", "mwccps2-b95-corpus"))
    ap.add_argument("--native", default=NATIVE)
    ap.add_argument("-j", type=int, default=8)
    ap.add_argument("--out", default=os.path.join(REPO, "build", "b95-residue-only.txt"))
    a = ap.parse_args()
    make_hooked()
    if a.case:
        keep = os.path.join(tempfile.mkdtemp(prefix="b95-resid-keep-"), "native.o")
        print(*one(a.case, a.native, keep))
        if os.path.isfile(keep):
            subprocess.run(
                [
                    sys.executable,
                    os.path.join(REPO, "tools", "mwccps2", "corpus", "objdiff.py"),
                    os.path.join(a.case, "expected.o"),
                    keep,
                ]
            )
        return
    ids = {d[:12]: d for d in os.listdir(a.corpus)}
    cases = []
    for line in open(a.log):
        m = re.match(r"(\S+)\s+(\w{12}) (\S*)", line)
        if m and m.group(2) in ids:
            cases.append((ids[m.group(2)], m.group(3)))
    counts = {}
    rows = []
    with cf.ThreadPoolExecutor(a.j) as ex:
        for (d, target), (st, n) in zip(cases, ex.map(lambda c: one(os.path.join(a.corpus, c[0]), a.native), cases)):
            counts[st] = counts.get(st, 0) + 1
            rows.append((st, d, target, n))
    with open(a.out, "w") as f:
        for st, d, target, n in sorted(rows):
            f.write(f"{st} {d} {target} {n}\n")
    print(f"{len(cases)} failing cases: " + ", ".join(f"{k} {v}" for k, v in sorted(counts.items())) + f" -> {a.out}")


if __name__ == "__main__":
    main()
