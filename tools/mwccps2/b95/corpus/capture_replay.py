#!/usr/bin/env python3
"""Replay the other PS2 corpora through the original mwccps2 3.0.1 build 95.

    capture_replay.py [--out build/mwccps2-b95-corpus] [-j 8] [LABEL=DIR ...]

(tools/mwccps2/b011126/capture.py's method.) The default source is the b198 corpus, which holds
every PS2 corpus's inputs once (Persona 4, Persona 3 FES, Yakuza, Monster Hunter, Silent Hill 3,
Duelists of the Roses). Each case is compiled with its own input, headers and argv by the
original b95 (orig/PS2_3_0_1_b95/mwccps2.exe) under wibo with an empty environment, as
tools/mwccps2/corpus/run_corpus.py runs a case, so the expected objects are b95's.

b95 has no -gccdep: it is dropped from argv, and with -MD b95 writes <input stem>.d into the
working directory (depfile_rel {cwd}/<stem>.d). Cases b95 rejects (options or pragmas it does not
have, errors) go to rejected.txt; a case whose object differs when compiled again from a much
longer work directory goes to nondeterministic.txt (still written). Existing cases are kept.
"""

import argparse
import concurrent.futures as cf
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "corpus"))
from run_corpus import dep_paths  # noqa: E402

EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
WIBO = os.environ.get("WIBO", os.path.join(REPO, "build", "tools", "wibo"))
TIMEOUT = int(os.environ.get("CORPUS_TIMEOUT", "400"))
DL = os.path.expanduser("~/Downloads")
SOURCES = [("b198", f"{DL}/sotn-mwccps2-b198/build/mwccps2-b198-corpus")]
LONG = "b95-determinism-check-" + "x" * 96 + "-"


def b95_argv(argv):
    return [a for a in argv if a != "-gccdep"]


def case_key(case_dir, argv, input_name):
    h = hashlib.sha1()
    h.update(json.dumps([argv[1:], input_name]).encode())
    h.update(open(os.path.join(case_dir, "input.c"), "rb").read())
    root = os.path.join(case_dir, "root")
    for r, ds, fs in os.walk(root):
        ds.sort()
        for f in sorted(fs):
            p = os.path.join(r, f)
            h.update(b"\0" + os.path.relpath(p, root).encode() + b"\0" + open(p, "rb").read())
    return h.hexdigest()


def compile_case(case_dir, argv, input_name, prefix):
    work = tempfile.mkdtemp(prefix=prefix)
    root = os.path.join(case_dir, "root")
    if os.path.isdir(root):
        shutil.copytree(root, work, dirs_exist_ok=True)
    for i, arg in enumerate(argv):
        d = arg[2:] if arg.startswith("-I") else (argv[i + 1] if arg == "-i" and i + 1 < len(argv) else None)
        if d and not os.path.isabs(d) and not d.startswith("{"):
            os.makedirs(os.path.join(work, d), exist_ok=True)
    src = os.path.join(work, ".in", input_name)
    os.makedirs(os.path.dirname(src))
    shutil.copyfile(os.path.join(case_dir, "input.c"), src)
    obj = os.path.join(work, ".out", "result.o")
    os.makedirs(os.path.dirname(obj))
    args = [a.replace("{input}", src).replace("{output}", obj) for a in argv[1:]]
    try:
        p = subprocess.run([WIBO, EXE, *args], cwd=work, capture_output=True, timeout=TIMEOUT, env={})
    except subprocess.TimeoutExpired:
        return "timeout", None, None, work, ""
    if p.returncode or not os.path.isfile(obj):
        return "rejected", None, None, work, (p.stdout + p.stderr).decode("latin1").strip()[-300:]
    dep = None
    if "-MD" in argv:
        d = os.path.join(work, os.path.splitext(input_name)[0] + ".d")
        if not os.path.isfile(d):
            return "rejected", None, None, work, "no depfile"
        dep = open(d, "rb").read()
    return "ok", open(obj, "rb").read(), dep, work, ""


def replay(label, case_dir, out, seen):
    meta = json.load(open(os.path.join(case_dir, "args.json")))
    argv = b95_argv(meta["argv"])
    argv[0] = "mwccps2.exe"
    input_name = meta.get("input_name", "input.c")
    key = case_key(case_dir, argv, input_name)
    tag = f"{label}:{os.path.basename(case_dir)}"
    target = meta.get("target") or ""
    if seen.setdefault(key, tag) != tag:
        return key, "dup", tag, target
    dst = os.path.join(out, key)
    if os.path.isdir(dst):
        return key, "have", tag, target
    st, obj, dep, work, info = compile_case(case_dir, argv, input_name, "b95-case-")
    try:
        if st != "ok":
            return key, st, tag, f"{target}: {info}"
        st2, obj2, _, work2, _ = compile_case(case_dir, argv, input_name, LONG)
        shutil.rmtree(work2, ignore_errors=True)
        nondet = st2 != "ok" or obj2 != obj
        tmp = dst + f".tmp{os.getpid()}"
        shutil.copytree(
            case_dir, tmp, ignore=shutil.ignore_patterns("actual.o", "actual_deps.json", "expected.o", "expected.d")
        )
        open(os.path.join(tmp, "expected.o"), "wb").write(obj)
        meta.pop("depfile_rel", None)
        meta.pop("headers", None)
        if dep is not None:
            open(os.path.join(tmp, "expected.d"), "wb").write(dep)
            meta["depfile_rel"] = "{cwd}/" + os.path.splitext(input_name)[0] + ".d"
            meta["headers"] = dep_paths(dep.decode("latin1"), work)
        src_tag = meta.get("b198_source")
        for k in ("b52", "b69", "b119", "b145", "b198", "b233", "b011126", "b198_source", "b011126_source"):
            meta.pop(k, None)
        meta["argv"] = argv
        meta["b95"] = True
        meta["b95_source"] = src_tag or tag
        json.dump(meta, open(os.path.join(tmp, "args.json"), "w"), indent=1)
        os.rename(tmp, dst)
        return key, "nondet" if nondet else "ok", tag, target
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("sources", nargs="*", help="LABEL=DIR (default: the b198 corpus)")
    ap.add_argument("--out", default=os.path.join(REPO, "build", "mwccps2-b95-corpus"))
    ap.add_argument("-j", type=int, default=8)
    ap.add_argument("--limit", type=int)
    a = ap.parse_args()
    sources = [tuple(s.split("=", 1)) for s in a.sources] or SOURCES
    os.makedirs(a.out, exist_ok=True)
    seen, lines, summary = {}, {"rejected": [], "nondet": []}, []
    for label, d in sources:
        cases = sorted(os.path.join(d, c) for c in os.listdir(d) if os.path.isfile(os.path.join(d, c, "args.json")))[
            : a.limit
        ]
        stats = {}
        with cf.ThreadPoolExecutor(a.j) as ex:
            for key, st, tag, info in ex.map(lambda c: replay(label, c, a.out, seen), cases):
                stats[st] = stats.get(st, 0) + 1
                if st in ("rejected", "timeout"):
                    lines["rejected"].append(f"{tag} {st} {info.splitlines()[0] if info else ''}")
                elif st == "nondet":
                    lines["nondet"].append(f"{key} {tag} {info}")
        line = f"{label}: {len(cases)} cases: " + ", ".join(f"{k} {v}" for k, v in sorted(stats.items()))
        print(line, flush=True)
        summary.append(line)
    for name, key in (("rejected.txt", "rejected"), ("nondeterministic.txt", "nondet")):
        p = os.path.join(a.out, name)
        old = set(open(p).read().splitlines()) if os.path.exists(p) else set()
        open(p, "w").write("".join(l + "\n" for l in sorted(old | set(lines[key]))))
    open(os.path.join(a.out, "summary.txt"), "a").write("".join(l + "\n" for l in summary))


if __name__ == "__main__":
    main()
