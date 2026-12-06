#!/usr/bin/env python3
"""Compile the tests with the original compiler and another one and compare
the object files.

    test.py --cc build/PSP_3_0_1/native/x86_64/mwccpsp --orig "wibo orig/PSP_3_0_1/mwccpsp.exe"
    test.py --ps2 --cc build/PS2_3_0_1/native/x86_64/mwccps2 --orig "wibo orig/PS2_3_0_1/mwccps2.exe"
    test.py --arm --cc build/ARM_3_0_b137/mwccarm --orig "wibo orig/ARM_3_0_b137/mwccarm.exe"
    test.py --arm --orig-only --orig "wibo orig/ARM_3_0_b137/mwccarm.exe"

Each file in tests/ is compiled with every flag set below by both compilers,
and the outputs must be byte-identical. The files in tests/diag/ must produce
diagnostics: there the exit status and the compiler's messages must be
identical instead. So must they for any case the original rejects (an option
or a construct an older compiler lacks): both must fail alike. The files in tests/debug/ are compiled with debug info
(DEBUG_FLAGS). --ps2 tests the PS2 compiler (PS2_FLAGS as well).

--arm tests the Nintendo DS ARM compiler (mwccarm, tools/mwccarm): its options are not the MIPS
ones, so the flag sets are ARM_FLAGS (ARM and Thumb code, as Pokemon HeartGold/SoulSilver builds),
ARM_DEBUG_FLAGS and ARM_COMMON, and the objects compared are ARM ELF. --orig-only compiles every case
with the original alone and lists those it rejects (to check what of the corpus a compiler takes).

tests/known-failures-<psp|ps2>.txt lists the cases ("file flags", or "file
diag") the decompilation doesn't reproduce yet: they are run and reported but
don't fail the run. Any other difference does, and a listed case that now
passes is reported so the list can shrink.
"""

import argparse
import concurrent.futures as cf
import glob
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))

FLAGS = [
    "-Op -opt nointrinsics",
    "-O0 -opt nointrinsics",
    "-O4,p -opt nointrinsics",
    "-O4,s -opt nointrinsics",
    "-Op -opt intrinsics -fp single",
    "-O4,p -fp off",
    "-O4,p -fl fastmath",
]
# the PS2 compiler takes the same options; these are as Persona 4 builds
PS2_FLAGS = [
    "-O4,p -inline auto",
    "-O2 -opt nointrinsics",
]
DEBUG_FLAGS = ["-g -Op -opt nointrinsics", "-g -O0 -opt nointrinsics"]
# mwccarm: ARM (arm946e, the DS's ARM9) and Thumb code at the levels the DS games use
ARM_FLAGS = [
    "-O4,p -proc arm946e",
    "-O4,s -proc arm946e",
    "-O0 -proc arm946e",
    "-O4,p -proc arm946e -thumb",
    "-O4,s -proc arm946e -thumb -interworking",
    "-O4,p -proc arm946e -fp soft -inline on,noauto -enum int",
]
ARM_DEBUG_FLAGS = ["-g -O4,p -proc arm946e", "-g -O0 -proc arm946e -thumb"]
ARM_COMMON = ["-c", "-char", "unsigned"]
TIMEOUT = 120  # seconds a compile may take
COMMON = ["-c", "-sdatathreshold", "0", "-char", "unsigned"]
LANG = {".c": ["-lang", "c"], ".cpp": ["-lang", "c++", "-Cpp_exceptions", "on"]}


def compile_one(cc, src, flags, out):
    """(object or None, (exit status, messages))"""
    work = os.path.dirname(out)
    lang = LANG[os.path.splitext(src)[1]]
    try:
        proc = subprocess.run(
            [*cc, *COMMON, *lang, *flags.split(), "-o", out, src], cwd=work, capture_output=True, timeout=TIMEOUT
        )
    except subprocess.TimeoutExpired:
        return None, ("timeout", f"timed out after {TIMEOUT} s")
    diag = (proc.returncode, (proc.stdout + proc.stderr).decode("latin1"))
    if proc.returncode != 0 or not os.path.isfile(out):
        return None, diag
    return open(out, "rb").read(), diag


def run(cc, orig, src, flags):
    work = tempfile.mkdtemp(prefix="mwccpsp-extra-")
    try:
        want, want_diag = compile_one(orig, src, flags, os.path.join(work, "want.o"))
        got, got_diag = compile_one(cc, src, flags, os.path.join(work, "got.o"))
        if want is None:
            # the original rejects it: ours must fail alike
            if got is None and (want_diag[0], normalize(want_diag[1])) == (got_diag[0], normalize(got_diag[1])):
                return "ok", None
            return "error(orig)", "--- original\n%s\n--- ours\n%s" % (want_diag[1][-1500:], got_diag[1][-1500:])
        if got is None:
            return "error", got_diag[1][-1500:]
        return ("ok" if got == want else "differs"), None
    finally:
        shutil.rmtree(work, ignore_errors=True)


def normalize(text):
    """What differs only by how each compiler was started: the program name in
    the banners, the drive and separators of file names (and so the width of
    the rule under them)."""
    text = text.replace("\r\n", "\n")
    text = re.sub(r"(?m)^### \S+ ", "### mwcc ", text)
    text = re.sub(
        r"(?m)^(#\s+(?:File|In|From): )(.*)$",
        lambda m: m.group(1) + re.sub(r"^[A-Za-z]:", "", m.group(2)).replace("\\", "/"),
        text,
    )
    return re.sub(r"(?m)^# -+$", "# ---", text)


def run_diag(cc, orig, src):
    out = []
    for c in (orig, cc):
        work = tempfile.mkdtemp(prefix="mwccpsp-diag-")
        try:
            lang = LANG[os.path.splitext(src)[1]]
            try:
                p = subprocess.run(
                    [*c, *COMMON, *lang, "-Op", "-o", "out.o", src], cwd=work, capture_output=True, timeout=TIMEOUT
                )
                out.append((p.returncode, normalize((p.stdout + p.stderr).decode("latin1"))))
            except subprocess.TimeoutExpired:
                out.append(("timeout", ""))
        finally:
            shutil.rmtree(work, ignore_errors=True)
    if out[0] == out[1]:
        return "ok", None
    return "differs", "--- original\n%s\n--- ours\n%s" % (out[0][1][-1500:], out[1][1][-1500:])


def orig_only(orig, jobs, j):
    """Compile every case with the original alone; list the ones it rejects."""

    def one(job):
        s, f = job
        work = tempfile.mkdtemp(prefix="mwcc-orig-")
        try:
            return job, compile_one(orig, s, f, os.path.join(work, "want.o"))
        finally:
            shutil.rmtree(work, ignore_errors=True)

    rejected = 0
    with cf.ThreadPoolExecutor(j) as ex:
        for (s, f), (obj, diag) in sorted(ex.map(one, jobs)):
            if obj is None:
                rejected += 1
                first = next((x for x in diag[1].splitlines() if x.strip() and not x.startswith("#")), "")
                print(f"rejected     {os.path.basename(s)} {f}: {first.strip()[:160]}")
    print(f"{len(jobs) - rejected}/{len(jobs)} compiled by the original, {rejected} rejected")
    return 0


def main():
    global COMMON
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", help="compiler command under test")
    ap.add_argument("--orig", required=True, help="original compiler command")
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--ps2", action="store_true", help="the compilers are the PS2 ones (mwccps2)")
    ap.add_argument("--arm", action="store_true", help="the compilers are the DS ARM ones (mwccarm)")
    ap.add_argument("--orig-only", action="store_true", help="only list the cases the original rejects")
    ap.add_argument("--known", help="expected failures (default: tests/known-failures-<psp|ps2|arm>.txt)")
    a = ap.parse_args()
    if not a.cc and not a.orig_only:
        ap.error("--cc is required (or --orig-only)")
    kind = "arm" if a.arm else "ps2" if a.ps2 else "psp"
    known_p = a.known or os.path.join(HERE, "tests", f"known-failures-{kind}.txt")
    known = set()
    if os.path.exists(known_p):
        known = {l.split("#")[0].strip() for l in open(known_p)} - {""}
    flags = FLAGS + (PS2_FLAGS if a.ps2 else [])
    debug_flags = DEBUG_FLAGS
    if a.arm:
        COMMON = ARM_COMMON
        flags, debug_flags = ARM_FLAGS, ARM_DEBUG_FLAGS
    # the compilers run in temporary directories: make relative paths absolute
    cc = [os.path.abspath(x) if os.path.exists(x) else x for x in shlex.split(a.cc or "")]
    orig = [os.path.abspath(x) if os.path.exists(x) else x for x in shlex.split(a.orig)]
    srcs = sorted(glob.glob(os.path.join(HERE, "tests", "*.c")) + glob.glob(os.path.join(HERE, "tests", "*.cpp")))
    diags = sorted(
        glob.glob(os.path.join(HERE, "tests", "diag", "*.c")) + glob.glob(os.path.join(HERE, "tests", "diag", "*.cpp"))
    )
    debug = sorted(
        glob.glob(os.path.join(HERE, "tests", "debug", "*.c"))
        + glob.glob(os.path.join(HERE, "tests", "debug", "*.cpp"))
    )
    jobs = (
        [(s, f) for s in srcs for f in flags]
        + [(s, f) for s in debug for f in debug_flags]
        + [(s, "diag") for s in diags]
    )
    if a.orig_only:
        return orig_only(orig, [(s, f) for s, f in jobs if f != "diag"], a.j)
    bad = expected = 0
    fixed = []
    with cf.ThreadPoolExecutor(a.j) as ex:
        futs = {
            (ex.submit(run_diag, cc, orig, s) if f == "diag" else ex.submit(run, cc, orig, s, f)): (s, f)
            for s, f in jobs
        }
        for fut in cf.as_completed(futs):
            s, f = futs[fut]
            status, msg = fut.result()
            case = f"{os.path.basename(s)} {f}"
            if status == "ok":
                if case in known:
                    fixed.append(case)
                continue
            if case in known:
                expected += 1
                print(f"{status:12} {case} (known)")
                continue
            bad += 1
            print(f"{status:12} {case}")
            if msg:
                print(msg)
    for case in sorted(fixed):
        print(f"now identical, remove it from {os.path.basename(known_p)}: {case}")
    ok = len(jobs) - bad - expected
    print(f"{ok}/{len(jobs)} identical, {expected} known failures, {bad} new failures")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    sys.exit(main())
