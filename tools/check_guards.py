#!/usr/bin/env python3
"""Reject version guards that bypass the version axis (include/compiler/mwcc_core.h).

    check_guards.py [FILE ...]

Outside mwcc_core.h, code tests a build through MWCC_VER/MWCC_OLD and their helpers (V301_SINCE,
V301_BEFORE, PS2_*, PSP_*, ARM_*, MWCC_ARM, OLD_SINCE, OLD_BEFORE, OLD_IS, MWCC_OLD_LATE, ...). This
rejects, outside comments:
  - the build inputs and the retired per-build macros: MWCCPS2_BUILD, MWCCPSP_BUILD, MWCCARM,
    MWCCARM_BUILD, MWCC_CORE*, MWCCPSP_B<n>, MWCCPS2_B<n>
  - a bare comparison of MWCC_VER or MWCC_OLD: both are 0 on the other line, so `MWCC_VER < 205`
    would also hold in every old-line build (V301_BEFORE(205) does not)
src/msl, src/runtime and include/msl are exempt: the host's C library and runtime, whose build passes
them -DMWCCPS2_BUILD directly to pick the library version.
With no FILE, checks every tracked .c, .cpp and .h under src/ and include/.
"""

import os
import re
import subprocess
import sys

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
DEFINITIONS = {"include/compiler/mwcc_core.h"}
EXEMPT = ("src/msl/", "src/runtime/", "include/msl/")
RETIRED = re.compile(
    r"\b(MWCCPS2_BUILD|MWCCPSP_BUILD|MWCCARM|MWCCARM_BUILD|MWCC_CORE\w*|MWCCPSP_B\d+\w*|MWCCPS2_B\d+\w*)\b"
)
OP = r"(==|!=|<=|>=|<|>)"
BARE = re.compile(rf"\b(MWCC_VER|MWCC_OLD)\s*{OP}|{OP}\s*\b(MWCC_VER|MWCC_OLD)\b|!\s*MWCC_VER\b")
# helper-produced names that are fine (the per-build tool knobs, not version tests)
ALLOWED = re.compile(r"\bMWCCPS2_B(210_PARTIAL|233_\w+|69_\w+|52_ON|119_RESIDUE)\b")


def strip_comments(text):
    def keep_newlines(m):
        return re.sub(r"[^\n]", " ", m.group(0))

    text = re.sub(r'"(\\.|[^"\\\n])*"', keep_newlines, text)
    text = re.sub(r"/\*.*?\*/", keep_newlines, text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def check(path):
    rel = os.path.relpath(os.path.abspath(path), REPO).replace(os.sep, "/")
    if rel in DEFINITIONS or rel.startswith(EXEMPT):
        return []
    with open(path, errors="replace") as f:
        text = strip_comments(f.read())
    out = []
    for n, line in enumerate(text.split("\n"), 1):
        for m in RETIRED.finditer(line):
            if not ALLOWED.match(line, m.start()):
                out.append(f"{rel}:{n}: {m.group(0)}: test the version axis instead (include/compiler/mwcc_core.h)")
        for m in BARE.finditer(line):
            out.append(f"{rel}:{n}: bare comparison '{m.group(0).strip()}': use V301_*/OLD_* (mwcc_core.h)")
    return out


def main():
    files = sys.argv[1:]
    if not files:
        ls = subprocess.run(
            ["git", "ls-files", "src", "include"], cwd=REPO, capture_output=True, text=True, check=True
        ).stdout.split()
        files = [os.path.join(REPO, f) for f in ls if f.endswith((".c", ".cpp", ".h"))]
    problems = [p for f in files for p in check(f)]
    for p in problems:
        print(p)
    if problems:
        sys.exit(f"{len(problems)} version guard(s) bypass the version axis")


if __name__ == "__main__":
    main()
