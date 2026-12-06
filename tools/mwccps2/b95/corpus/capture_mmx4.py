#!/usr/bin/env python3
"""Capture the Mega Man X4 (Mega Man X Collection, PS2) corpus for mwccps2 3.0.1 build 95.

    capture_mmx4.py --mmx4 ~/Downloads/mmx4 [--rev ps2/full] [--out build/mwccps2-b95-corpus]
                    [-j 8] [--variants all|project] [--limit N]

The MMX4 PS2 port (MMX4.BIN in SLUS-21370) was compiled with b95; its decompilation builds it
with the project flags of tools/ps2/build.py. REV of the mmx4 checkout is exported with
git archive (the checkout is not touched) into build/mmx4-<rev>, and every C file of
src/main (except psxsdk) and src/ps2 is compiled by the original b95 under wibo
with an empty environment (the original reads uninitialised memory, so its output can depend
on it), once per flag variant:

    project   the project flags (-O4,p -inline auto ...)
    O0, O1, O2, O3, O4s, O4p-noinline   the same with another optimisation setting
    O4p-sdata the project flags with the default small-data threshold ($gp-relative globals)

A case is written in the corpus layout tools/mwccps2/corpus/run_corpus.py replays: args.json,
input.c, root/ (every header the depfile lists, prefix file included), expected.o, expected.d
(b95's -MD depfile, which it writes into the working directory as <input stem>.d).
Determinism: each case is compiled a second time from a work directory with a much longer
path; if the objects differ the case is listed in nondeterministic.txt (and still written).
Cases the original rejects are listed in rejected.txt. Existing case directories are kept.
"""

import argparse
import concurrent.futures as cf
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "corpus"))
from run_corpus import dep_paths  # noqa: E402

EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
WIBO = os.environ.get("WIBO", os.path.join(REPO, "build", "tools", "wibo"))
TIMEOUT = int(os.environ.get("CORPUS_TIMEOUT", "400"))
# tools/ps2/build.py's CFLAGS (ps2/full), without -c and -stderr
PROJECT = [
    "-O4,p",
    "-inline",
    "auto",
    "-sdatathreshold",
    "0",
    "-nostdinc",
    "-nosyspath",
    "-relax_pointers",
    "-enum",
    "int",
    "-DSKIP_ASM",
    "-DMMX4_PS2",
    "-DMMX4_COLLECTION",
    "-prefix",
    "ps2/prefix.h",
    "-i",
    "ps2/sysinc",
    "-i",
    "include",
    "-i",
    "include/psy-q-4.0",
]
VARIANTS = {
    "project": PROJECT,
    "O0": [a if a != "-O4,p" else "-O0" for a in PROJECT],
    "O2": [a if a != "-O4,p" else "-O2" for a in PROJECT],
    "O3": [a if a != "-O4,p" else "-O3" for a in PROJECT],
    "O4s": [a if a != "-O4,p" else "-O4,s" for a in PROJECT],
    "O4p-noinline": [a if a != "auto" else "off" for a in PROJECT],
    "O1": [a if a != "-O4,p" else "-O1" for a in PROJECT],
    # the default small-data threshold: $gp-relative globals
    "O4p-sdata": [a for i, a in enumerate(PROJECT) if a != "-sdatathreshold" and PROJECT[i - 1] != "-sdatathreshold"],
}
LONG = "b95-determinism-check-" + "x" * 96 + "-"


def export(mmx4, rev, dst):
    if os.path.isdir(dst):
        return dst
    tmp = dst + ".tmp"
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    p = subprocess.run(["git", "-C", mmx4, "archive", "--format=tar", rev], capture_output=True, check=True)
    import io

    with tarfile.open(fileobj=io.BytesIO(p.stdout)) as t:
        t.extractall(tmp, filter="data")
    os.rename(tmp, dst)
    return dst


def sources(tree):
    out = []
    # tests/main is host-side test code (none of it builds with the PS2 flags)
    for top in ("src/main", "src/ps2"):
        for root, _, files in os.walk(os.path.join(tree, top)):
            if "/psxsdk" in root:
                continue
            out += [os.path.relpath(os.path.join(root, f), tree) for f in files if f.endswith(".c")]
    return sorted(out)


def compile_in(tree, src, flags, prefix):
    """Compile src from a copy of the include tree in a fresh directory (the case layout).
    Returns (ok, obj, dep, work, msg)."""
    work = tempfile.mkdtemp(prefix=prefix)
    for d in ("include", "ps2"):
        shutil.copytree(os.path.join(tree, d), os.path.join(work, d), symlinks=True)
    name = os.path.basename(src)
    inp = os.path.join(work, ".in", name)
    os.makedirs(os.path.dirname(inp))
    shutil.copyfile(os.path.join(tree, src), inp)
    obj = os.path.join(work, ".out", "result.o")
    os.makedirs(os.path.dirname(obj))
    argv = ["-c", *flags, "-MD", "-o", obj, inp]
    try:
        p = subprocess.run([WIBO, EXE, *argv], cwd=work, capture_output=True, timeout=TIMEOUT, env={})
    except subprocess.TimeoutExpired:
        return False, None, None, work, "timeout"
    # b95 has no -gccdep; -MD writes <input stem>.d into the working directory
    dep = os.path.join(work, os.path.splitext(name)[0] + ".d")
    if p.returncode or not os.path.isfile(obj) or not os.path.isfile(dep):
        return False, None, None, work, (p.stdout + p.stderr).decode("latin1").strip()[-300:]
    return True, open(obj, "rb").read(), open(dep, "rb").read(), work, ""


def capture(tree, src, variant, out):
    flags = VARIANTS[variant]
    argv = ["mwccps2.exe", "-c", *flags, "-MD", "-o", "{output}", "{input}"]
    name = os.path.basename(src)
    code = open(os.path.join(tree, src), "rb").read()
    ok, obj, dep, work, msg = compile_in(tree, src, flags, "b95-case-")
    try:
        if not ok:
            return "rejected", f"{variant}:{src} {msg.splitlines()[-1] if msg else ''}"
        headers = dep_paths(dep.decode("latin1"), work)
        h = hashlib.sha1()
        h.update(json.dumps([argv[1:], name]).encode())
        h.update(code)
        for rel in sorted(headers):
            h.update(b"\0" + rel.encode() + b"\0" + open(os.path.join(work, rel), "rb").read())
        key = h.hexdigest()
        dst = os.path.join(out, key)
        if os.path.isdir(dst):
            return "have", key
        ok2, obj2, dep2, work2, _ = compile_in(tree, src, flags, LONG)
        shutil.rmtree(work2, ignore_errors=True)
        nondet = not ok2 or obj2 != obj
        tmp = dst + f".tmp{os.getpid()}"
        os.makedirs(os.path.join(tmp, "root"))
        for rel in headers:
            if rel.startswith(".."):
                continue
            os.makedirs(os.path.dirname(os.path.join(tmp, "root", rel)), exist_ok=True)
            shutil.copyfile(os.path.join(work, rel), os.path.join(tmp, "root", rel))
        open(os.path.join(tmp, "input.c"), "wb").write(code)
        open(os.path.join(tmp, "expected.o"), "wb").write(obj)
        open(os.path.join(tmp, "expected.d"), "wb").write(dep)
        meta = {
            "argv": argv,
            "target": f"mmx4:{src}",
            "variant": variant,
            "input_name": name,
            "depfile_rel": "{cwd}/" + os.path.splitext(name)[0] + ".d",
            "headers": headers,
            "b95": True,
        }
        json.dump(meta, open(os.path.join(tmp, "args.json"), "w"), indent=1)
        os.rename(tmp, dst)
        return ("nondet" if nondet else "ok"), key
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mmx4", default=os.path.expanduser("~/Downloads/mmx4"))
    ap.add_argument("--rev", default="ps2/full")
    ap.add_argument("--out", default=os.path.join(REPO, "build", "mwccps2-b95-corpus"))
    ap.add_argument("-j", type=int, default=8)
    ap.add_argument("--variants", default="all", help="all, or a comma-separated list of " + ", ".join(VARIANTS))
    ap.add_argument("--limit", type=int)
    a = ap.parse_args()
    tree = export(a.mmx4, a.rev, os.path.join(REPO, "build", "mmx4-" + a.rev.replace("/", "-")))
    variants = list(VARIANTS) if a.variants == "all" else a.variants.split(",")
    srcs = sources(tree)[: a.limit]
    os.makedirs(a.out, exist_ok=True)
    jobs = [(s, v) for v in variants for s in srcs]
    stats, lines = {}, {"rejected": [], "nondet": []}
    with cf.ThreadPoolExecutor(a.j) as ex:
        for (s, v), (st, info) in zip(jobs, ex.map(lambda j: capture(tree, j[0], j[1], a.out), jobs)):
            stats[st] = stats.get(st, 0) + 1
            if st == "rejected":
                lines["rejected"].append(info)
            elif st == "nondet":
                lines["nondet"].append(f"{info} {v}:{s}")
    for fname, key in (("rejected.txt", "rejected"), ("nondeterministic.txt", "nondet")):
        p = os.path.join(a.out, fname)
        old = set(open(p).read().splitlines()) if os.path.exists(p) else set()
        open(p, "w").write("".join(l + "\n" for l in sorted(old | set(lines[key]))))
    line = f"mmx4 {a.rev}: {len(srcs)} files x {len(variants)} variants: " + ", ".join(
        f"{k} {n}" for k, n in sorted(stats.items())
    )
    print(line)
    open(os.path.join(a.out, "summary.txt"), "a").write(line + "\n")


if __name__ == "__main__":
    main()
