#!/usr/bin/env python3
"""The x86 offsets of CompilerLinkerOptions' fields for a PS2 build, from our struct definition.

    copts_layout.py [BUILD]       prints `0xOFF name` for MWCCPS2_BUILD=BUILD (default 95)

Compiles a file that stores offsetof() of every field of the MWCCPSP struct
(include/compiler/CParser.h) with clang for i386 and reads the values from the assembly, so
the layout is exactly what the #if blocks give for that build. layout(build) returns
{offset: (type, name)} for other tools (gen_opcode_table.py).
"""

import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))


def fields():
    hdr = open(os.path.join(REPO, "include", "compiler", "CParser.h")).read()
    start = hdr.index("struct CompilerLinkerOptions {\n    // mwccpsp 3.0.1 layout")
    body = hdr[start : hdr.index("\n};", start)]
    out = []
    for m in re.finditer(r"^\s+((?:unsigned |signed )?\w+)\s+(\w+)(\[\d+\])?;", body, re.M):
        out.append((m.group(1), m.group(2)))
    for m in re.finditer(r"^\s+(SInt16|UInt16|SInt32|UInt32)\s*\n\s+(\w+);", body, re.M):
        out.append((m.group(1), m.group(2)))
    return out


def layout(build=95):
    fl = fields()
    src = ['#include "compiler/common.h"', '#include "compiler/CParser.h"', "#include <stddef.h>"]
    names, seen = [], set()
    for t, n in fl:
        if n not in seen:
            seen.add(n)
            names.append((t, n))
    # each field in its own #ifdef-proof probe: a field absent in this build fails to compile, so
    # probe with __builtin_offsetof inside a GNU statement guarded by __has_member is not
    # available; instead compile once per absent field set (iteratively drop the failing ones)
    present = list(names)
    with tempfile.TemporaryDirectory() as d:
        while True:
            body = src + [f"unsigned off_{n} = offsetof(CompilerLinkerOptions, {n});" for _, n in present]
            p = os.path.join(d, "probe.c")
            open(p, "w").write("\n".join(body) + "\n")
            r = subprocess.run(
                [
                    "clang",
                    "-target",
                    "i386-pc-linux-gnu",
                    "-S",
                    "-o",
                    "-",
                    "-w",
                    "-DMWCCPS2=1",
                    f"-DMWCCPS2_BUILD={build}",
                    "-DMWCCPSP=1",
                    "-DVERSION=4",
                    "-Iinclude",
                    "-Iinclude/libc",
                    "-fsigned-char",
                    "-std=gnu17",
                    "-fshort-enums",
                    "-fms-extensions",
                    "-fgnu89-inline",
                    "-Wno-everything",
                    p,
                ],
                cwd=REPO,
                capture_output=True,
                text=True,
            )
            if r.returncode == 0:
                break
            bad = set(re.findall(r"no member named '(\w+)'", r.stderr))
            if not bad:
                sys.exit(r.stderr[-2000:])
            present = [x for x in present if x[1] not in bad]
        out = {}
        cur = None
        for line in r.stdout.splitlines():
            m = re.match(r"^off_(\w+):", line)
            if m:
                cur = m.group(1)
                continue
            m = re.match(r"^\s+\.long\s+(\d+)", line)
            if m and cur:
                t = next(t for t, n in present if n == cur)
                out.setdefault(int(m.group(1)), (t, cur))
                cur = None
    return out


if __name__ == "__main__":
    b = int(sys.argv[1]) if len(sys.argv) > 1 else 95
    for o, (t, n) in sorted(layout(b).items()):
        print(f"{o:#05x} {n}")
