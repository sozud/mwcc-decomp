#!/usr/bin/env python3
"""Replay a golden corpus through a compiler and compare the outputs.

    run_corpus.py --corpus build/mwccps2-b95-corpus --cc "build/tools/wibo orig/PS2_3_0_1_b95/mwccps2.exe"
    run_corpus.py --corpus build/mwccps2-b95-corpus --cc build/PS2_3_0_1_b95/native/x86_64/mwccps2

(From the sotn-decomp tree's tools/mwccpsp/corpus/run_corpus.py.) A case is a directory:
args.json (argv with {input}/{output} placeholders, optional input_name, depfile_rel and the
headers the depfile must list), input.c, root/ (the headers, at their paths relative to the
compiler's working directory), expected.o and optionally expected.d.

Each case runs in a fresh directory holding the captured headers (case/root),
so a case does not depend on the state of the repository. A case passes when
the object file, and the dependency file if one was captured, are
byte-identical to what the original compiler produced.
"""

import argparse
import concurrent.futures as cf
import json
import os
import shlex
import shutil
import subprocess
import sys
import tempfile


def dep_paths(dep_text, cwd):
    """Dependencies from an mwcc -gccdep file, as paths relative to cwd.

    Under wibo the file names are Windows paths on drive Z: (Z:\\a\\b.h is
    /a/b.h). The first entry after the colon is the source file itself."""
    _, _, body = dep_text.partition(": ")
    names = [n for n in body.replace("\r\n", "\n").replace("\\\n", " ").split() if n != "\\"][1:]
    out = []
    for n in names:
        if len(n) > 2 and n[1] == ":":
            n = n[2:].replace("\\", "/")
        p = os.path.normpath(n)
        if os.path.isabs(p):
            # realpath on both sides: macOS /var is a symlink to /private/var
            p = os.path.relpath(os.path.realpath(p), os.path.realpath(cwd))
        out.append(p)
    return out


def run_case(case_dir, cc, keep, input_name, collect=None, collect_dir=None):
    meta = json.load(open(os.path.join(case_dir, "args.json")))
    input_name = meta.get("input_name", input_name)  # __FILE__ needs the original name
    work = tempfile.mkdtemp(prefix="mwcc-case-")
    try:
        root = os.path.join(case_dir, "root")
        if os.path.isdir(root):
            shutil.copytree(root, work, dirs_exist_ok=True)
        args = meta["argv"]
        for i, arg in enumerate(args):  # "../x.h" from -Idir (or -i dir) needs dir to exist
            d = arg[2:] if arg.startswith("-I") else (args[i + 1] if arg == "-i" and i + 1 < len(args) else None)
            if d and not os.path.isabs(d):
                os.makedirs(os.path.join(work, d), exist_ok=True)
        src = os.path.join(work, ".in", input_name)
        os.makedirs(os.path.dirname(src))
        shutil.copyfile(os.path.join(case_dir, "input.c"), src)
        out = os.path.join(work, ".out", "result.o")
        os.makedirs(os.path.dirname(out))
        argv = [a.replace("{input}", src).replace("{output}", out) for a in meta["argv"][1:]]
        proc = subprocess.run(
            [*cc, *argv], cwd=work, capture_output=True, timeout=int(os.environ.get("CORPUS_TIMEOUT", "180"))
        )
        if collect and os.path.isfile(os.path.join(work, collect)):
            shutil.copyfile(os.path.join(work, collect), os.path.join(collect_dir, os.path.basename(case_dir)))
        if proc.returncode != 0 or not os.path.isfile(out):
            return "error", (proc.stdout + proc.stderr).decode("latin1")[-2000:]
        got = open(out, "rb").read()
        want = open(os.path.join(case_dir, "expected.o"), "rb").read()
        if got != want:
            if keep:
                shutil.copyfile(out, os.path.join(case_dir, "actual.o"))
            return "obj-diff", f"{len(got)} vs {len(want)} bytes"
        if meta.get("depfile_rel"):
            rel = meta["depfile_rel"]
            d = rel.replace("{output_stem}", os.path.splitext(out)[0]).replace("{output}", out)
            d = d.replace("{cwd}", work)
            if not os.path.isfile(d):
                return "dep-missing", d
            got_deps = dep_paths(open(d, "rb").read().decode("latin1"), work)
            if got_deps != meta.get("headers", []):
                if keep:
                    json.dump(got_deps, open(os.path.join(case_dir, "actual_deps.json"), "w"), indent=1)
                return "dep-diff", f"{len(got_deps)} vs {len(meta.get('headers', []))} headers"
        return "ok", ""
    except subprocess.TimeoutExpired:
        return "timeout", ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus", default="build/mwccpsp-corpus")
    ap.add_argument("--cc", required=True, help="compiler command, e.g. 'bin/wibo bin/mwccpsp.exe'")
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--keep", action="store_true", help="save actual.o/actual.d next to failing cases")
    ap.add_argument("--filter", default="", help="only cases whose sotn target contains this")
    ap.add_argument("--input-name", default="input.c", help="file name the source is compiled under")
    ap.add_argument("--collect", help="file the compiler leaves in its cwd to keep per case")
    ap.add_argument("--collect-dir", default="build/mwccpsp-collect")
    ap.add_argument("--every", type=int, default=1, help="only every Nth case (a quick sample)")
    ap.add_argument("--cases", help="file listing case ids (directory names) to run")
    ap.add_argument("--fail-fast", action="store_true", help="stop at the first failing case")
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()

    cc = [os.path.abspath(x) if os.path.exists(x) else x for x in shlex.split(a.cc)]
    cases = sorted(
        os.path.join(a.corpus, c)
        for c in os.listdir(a.corpus)
        if os.path.isfile(os.path.join(a.corpus, c, "args.json"))
    )
    if a.filter:
        cases = [c for c in cases if a.filter in (json.load(open(c + "/args.json")).get("target") or "")]
    if a.cases:
        want = set(open(a.cases).read().split())
        cases = [c for c in cases if os.path.basename(c) in want]
    cases = cases[:: a.every]
    counts = {}
    with cf.ThreadPoolExecutor(a.j) as ex:
        if a.collect:
            os.makedirs(a.collect_dir, exist_ok=True)
        futs = {ex.submit(run_case, c, cc, a.keep, a.input_name, a.collect, a.collect_dir): c for c in cases}
        for f in cf.as_completed(futs):
            status, info = f.result()
            counts[status] = counts.get(status, 0) + 1
            if status != "ok":
                target = json.load(open(futs[f] + "/args.json")).get("target")
                print(f"{status:12} {os.path.basename(futs[f])[:12]} {target} {info}")
            if status != "ok" and a.fail_fast:
                for g in futs:
                    g.cancel()
                break
    total = sum(counts.values())
    print(
        f"{counts.get('ok', 0)}/{total} identical  "
        + "  ".join(f"{k}={v}" for k, v in sorted(counts.items()) if k != "ok")
    )
    return 0 if counts.get("ok", 0) == total else 1


if __name__ == "__main__":
    sys.exit(main())
