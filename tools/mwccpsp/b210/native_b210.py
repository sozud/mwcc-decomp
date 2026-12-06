#!/usr/bin/env python3
"""Build the native mwccpsp 3.0.1 build 210: build/PSP_3_0_1_b210/native/<arch>/mwccpsp.

    native_b210.py [-j N] [--arch x86_64|arm64] [--asan] [--only UNIT] [-o OUT] [--gen]

The same sources as mwccpsp b219, compiled with -DMWCCPSP_BUILD=210 (where 210 differs from 219
the code tests MWCCPSP_B210). Needs the original (get_orig.py) for the glue's data. Names come
from config/PSP_3_0_1b210/native (re/align.py: 219's names moved to 210).

--gen regenerates src/native/psp/b210/{exe_data,parser_tables,strings}.c from the original first
with the PSP generators (tools/mwccpsp/gen_*.py), reading 210's copies of the tables (219's
addresses moved through the address map; unnamed 210 addresses are written
psp210_func_/psp210_data_XXXXXXXX, which native_glue.py binds). The sources keep them checked in.

Other builds older than 219 (tools/mwccpsp/b205/native_b205.py, b201/native_b201.py, b192/native_b192.py) call main()
with their number.
"""

import contextlib
import io
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
PSP = os.path.join(REPO, "tools", "mwccpsp")
BUILD = EXE = CONFIG = DST = PREFIX = None


def set_build(n):
    global BUILD, EXE, CONFIG, DST, PREFIX
    BUILD = n
    EXE = os.path.join(REPO, "orig", f"PSP_3_0_1_b{BUILD}", "mwccpsp.exe")
    CONFIG = os.path.join(REPO, "config", f"PSP_3_0_1b{BUILD}", "native")
    DST = os.path.join(REPO, "src", "native", "psp", f"b{BUILD}")
    PREFIX = f"psp{BUILD}_"


def generate():
    sys.path.insert(0, PSP)
    sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
    import gen_native_data
    import gen_native_strings
    import gen_parser_psp
    import ps2_map

    addr, amap = ps2_map.ps2_address_map(CONFIG)
    # 210 address -> a name: plain names before func_/data_XXXXXXXX ones, statics by their
    # own name (as 219's tables were generated)
    by_va = {}
    for name in sorted(addr, key=lambda n: (n.startswith(("func_", "data_")), "/" in n, n)):
        if "$" in name:
            continue
        by_va.setdefault(addr[name], name.split("/")[-1])

    def at(va):
        t = amap(va)
        if t is None:
            sys.exit(f"no {BUILD} address for 219's 0x{va:08X}")
        return t

    os.makedirs(DST, exist_ok=True)
    gen_native_data.EXE = EXE
    gen_native_data.AT = at
    gen_native_data.SYMS = by_va
    gen_native_data.DST = os.path.join(DST, "exe_data.c")
    gen_native_data.PREFIX = PREFIX
    gen_native_data.main()
    roots = [(n, at(va)) for n, va in gen_parser_psp.ROOTS]
    g = gen_parser_psp.Gen(exe=EXE, syms=by_va, roots=roots, dst=os.path.join(DST, "parser_tables.c"), prefix=PREFIX)
    with contextlib.redirect_stdout(io.StringIO()) as log:
        g.run()
    print(log.getvalue().splitlines()[0])
    gen_native_strings.main(exe=EXE, dst=os.path.join(DST, "strings.c"))


def main(build):
    set_build(build)
    env = dict(os.environ, MWCCPSP_BUILD=str(BUILD))
    os.environ["MWCCPSP_BUILD"] = str(BUILD)
    args = sys.argv[1:]
    if "--gen" in args:
        args.remove("--gen")
        generate()
    sys.exit(subprocess.run([sys.executable, os.path.join(PSP, "native_build.py"), *args], env=env).returncode)


if __name__ == "__main__":
    main(210)
