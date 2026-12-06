#!/usr/bin/env python3
"""How much of each original compiler the decompiled sources reproduce exactly.

    exact.py [--compilers DIR] [--json-out DIR] [-j N] [--unit PATH ...] [mwccpsp|psp210|psp205|psp201|psp192|mwccps2|b52|b69|b87|b95|b103|b119|b151|b198|b205|b233|b020123|arm137|arm114|arm126|arm131|arm136|arm138|arm139 ...]

For each compiler (default: all four), every unit is compiled for Windows x86
with the host compiler and flags the original itself was built with (under
wibo), and every function of ours whose name places it in the original's
.text is compared with the original's bytes there, as the research tree's
hybrid build harness does before linking (match.py): equal bytes with
relocation slots masked, and every relocation pointing at the right target.

Exact = the share of the original's function table (functions.csv: each
function's start and size, read from the exe) whose function our source
reproduces this way, in bytes and in functions. Prints one line per compiler,
writes build/exact/<compiler>/match.csv (every compared function), and with
--json-out a shields.io endpoint badge per compiler (mwccpsp.json,
mwccps2.json, mwccps2-b52.json, mwccps2-b69.json). --unit compiles and
compares only the units whose path ends with PATH (and writes no badge), to
check one file quickly while working on it.

Inputs, per compiler (paths in COMPILERS):
  units     exact_units.json: each unit, its host compiler and arguments
            (the research harness's command lines, mapped to this tree's
            paths; $LIB is the CodeWarrior discs' MSL/runtime)
  names     where our names are in the original: symbols*.txt; mwccpsp's
            are found from the objects as the research harness does
            (psp_names.py) on top of config/PSP_3_0_1/symbols.manual.txt;
            psp210's (psp205's, psp201's, psp192's) the same on top of 219's
            names moved to 210 (205, 201, 192): config/PSP_3_0_1b210/native, tools/mwccpsp/b210/re/align.py
  exe       the original (each compiler's get_orig.py, or for mwccpsp the
            download in tools/mwccpsp/Dockerfile)

--compilers DIR (or $MWCC_COMPILERS; default build/mwcc-compilers) holds the
host compilers: cw92/, cw83/, cwpro6/, cwpro53/, cwpro5/ (mwcc.exe each) and lib/,
the compilers branch of github.com/sozud/mwcc-info. wibo is $WIBO, else
build/tools/wibo (fetched with tools/download_tool.py if missing).
mwccpsp's names need capstone (uv sync).
"""

import argparse
import concurrent.futures as cf
import csv
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))  # pe.py
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))  # ps2_map.py
from coff import Object, bind_pro6  # noqa: E402
from match import Resolver, check_relocs, check_relocs_pro53, compare, load_symbols  # noqa: E402
from pe import PE  # noqa: E402

B69 = os.path.join("tools", "mwccps2", "b69")
B52 = os.path.join("tools", "mwccps2", "b52")
B233 = os.path.join("tools", "mwccps2", "b233")
B020123 = os.path.join("tools", "mwccps2", "b020123")
COMPILERS = {
    "mwccpsp": {
        "label": "mwccpsp b219",
        "badge": "mwccpsp.json",
        "exe": "orig/PSP_3_0_1/mwccpsp.exe",
        "units": "config/PSP_3_0_1/exact_units.json",
        "functions": "config/PSP_3_0_1/functions.csv",
    },
    "psp210": {
        "label": "mwccpsp b210",
        "badge": "mwccpsp-b210.json",
        "exe": "orig/PSP_3_0_1_b210/mwccpsp.exe",
        # 219's units with -DMWCCPSP_BUILD=210 (the same host, CW 9.2); names are found as
        # 219's are, on top of 219's names moved to 210 (tools/mwccpsp/b210/re/align.py,
        # which also writes the address map and the function table)
        "units": "config/PSP_3_0_1b210/native/exact_units.json",
        "functions": "config/PSP_3_0_1b210/native/functions.csv",
        "map": "config/PSP_3_0_1b210/native",
        "psp_names": True,
    },
    "psp205": {
        "label": "mwccpsp b205",
        "badge": "mwccpsp-b205.json",
        "exe": "orig/PSP_3_0_1_b205/mwccpsp.exe",
        # as psp210: 219's units with -DMWCCPSP_BUILD=205, 219's names moved to 205
        # (tools/mwccpsp/b210/re/align.py --build 205)
        "units": "config/PSP_3_0_1b205/native/exact_units.json",
        "functions": "config/PSP_3_0_1b205/native/functions.csv",
        "map": "config/PSP_3_0_1b205/native",
        "psp_names": True,
    },
    "psp201": {
        "label": "mwccpsp b201",
        "badge": "mwccpsp-b201.json",
        "exe": "orig/PSP_3_0_1_b201/mwccpsp.exe",
        # as psp210: 219's units with -DMWCCPSP_BUILD=201, 219's names moved to 201
        # (tools/mwccpsp/b210/re/align.py --build 201)
        "units": "config/PSP_3_0_1b201/native/exact_units.json",
        "functions": "config/PSP_3_0_1b201/native/functions.csv",
        "map": "config/PSP_3_0_1b201/native",
        "psp_names": True,
    },
    "psp192": {
        "label": "mwccpsp b192",
        "badge": "mwccpsp-b192.json",
        "exe": "orig/PSP_3_0_1_b192/mwccpsp.exe",
        # as psp210: 219s units with -DMWCCPSP_BUILD=192, 219s names moved to 192
        # (tools/mwccpsp/b210/re/align.py --build 192)
        "units": "config/PSP_3_0_1b192/native/exact_units.json",
        "functions": "config/PSP_3_0_1b192/native/functions.csv",
        "map": "config/PSP_3_0_1b192/native",
        "psp_names": True,
    },
    "mwccps2": {
        "label": "mwccps2 b210",
        "badge": "mwccps2.json",
        "exe": "orig/PS2_3_0_1/mwccps2.exe",
        "units": "config/PS2_3_0_1/exact_units.json",
        "functions": "config/PS2_3_0_1/functions.csv",
        # a unit that needs the PSP compiler's layouts (none today) is
        # compiled without -DMWCCPS2=1, as the research harness does
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1",
    },
    "b198": {
        "label": "mwccps2 b198",
        "badge": "mwccps2-b198.json",
        "exe": "orig/PS2_3_0_1_b198/mwccps2.exe",
        # b210's units with -DMWCCPS2_BUILD=198; the name map, address map and
        # function table come from the sotn-decomp tree's MWCCPS2_BUILD=198 work
        "units": "config/PS2_3_0_1b198/native/exact_units.json",
        "functions": "config/PS2_3_0_1b198/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b198/native",
    },
    "b205": {
        "label": "mwccps2 b205",
        "badge": "mwccps2-b205.json",
        "exe": "orig/PS2_3_0_1_b205/mwccps2.exe",
        # b198's units with -DMWCCPS2_BUILD=205; the name map, address map and function
        # table are b198's and b210's moved to b205 (tools/mwccps2/b205/gen_config.py)
        "units": "config/PS2_3_0_1b205/native/exact_units.json",
        "functions": "config/PS2_3_0_1b205/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b205/native",
    },
    "b151": {
        "label": "mwccps2 b151",
        "badge": "mwccps2-b151.json",
        "exe": "orig/PS2_3_0_1_b151/mwccps2.exe",
        # b198's units with -DMWCCPS2_BUILD=151; the name map, address map and function
        # table are b198's and b119's moved to b151 (tools/mwccps2/b151/gen_config.py)
        "units": "config/PS2_3_0_1b151/native/exact_units.json",
        "functions": "config/PS2_3_0_1b151/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b151/native",
    },
    "b119": {
        "label": "mwccps2 b119",
        "badge": "mwccps2-b119.json",
        "exe": "orig/PS2_3_0_1_b119/mwccps2.exe",
        # b210's units with -DMWCCPS2_BUILD=119 (Persona 3 FES's compiler); the
        # name map, address map and function table come from the sotn-decomp
        # tree's MWCCPS2_BUILD=119 work (tools/mwccps2/b119/get_orig.py)
        "units": "config/PS2_3_0_1b119/native/exact_units.json",
        "functions": "config/PS2_3_0_1b119/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b119/native",
    },
    "b103": {
        "label": "mwccps2 b103",
        "badge": "mwccps2-b103.json",
        "exe": "orig/PS2_3_0_1_b103/mwccps2.exe",
        # b119's units with -DMWCCPS2_BUILD=103 (host CodeWarrior 9.2, as b119); the name map,
        # address map and function table are b119's and b95's moved to b103
        # (tools/mwccps2/b103/gen_config.py)
        "units": "config/PS2_3_0_1b103/native/exact_units.json",
        "functions": "config/PS2_3_0_1b103/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b103/native",
    },
    "b95": {
        "label": "mwccps2 b95",
        "badge": "mwccps2-b95.json",
        "exe": "orig/PS2_3_0_1_b95/mwccps2.exe",
        # b210's units with -DMWCCPS2_BUILD=95 (Mega Man X Collection: MMX4), built with
        # CodeWarrior for Windows 8.3 (cw83: mwcc 3.0.3 build 343); the name map, address map and
        # function table come from tools/mwccps2/b95/re (gen_config.py)
        "units": "config/PS2_3_0_1b95/native/exact_units.json",
        "functions": "config/PS2_3_0_1b95/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b95/native",
    },
    "arm137": {
        "label": "mwccarm b137",
        "badge": "mwccarm-b137.json",
        "exe": "orig/ARM_3_0_b137/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 137 (Pokemon HeartGold/SoulSilver; tools/mwccarm/b137/get_orig.py):
        # PSP 219's units with -DMWCCARM=1 -DMWCCARM_BUILD=137 (host CW 9.2); the name map, address map
        # and function table come from tools/mwccarm/b137/re (discover.py, near.py, gen_config.py)
        "units": "config/ARM_3_0_b137/exact_units.json",
        "functions": "config/ARM_3_0_b137/functions.csv",
        "map": "config/ARM_3_0_b137",
    },
    "arm114": {
        "label": "mwccarm b114",
        "badge": "mwccarm-b114.json",
        "exe": "orig/ARM_3_0_b114/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 114 (2006-03-30, "2.0base"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=114 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b114 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b114/exact_units.json",
        "functions": "config/ARM_3_0_b114/functions.csv",
        "map": "config/ARM_3_0_b114",
    },
    "arm126": {
        "label": "mwccarm b126",
        "badge": "mwccarm-b126.json",
        "exe": "orig/ARM_3_0_b126/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 126 (2006-10-13, "2.0sp1p2"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=126 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b126 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b126/exact_units.json",
        "functions": "config/ARM_3_0_b126/functions.csv",
        "map": "config/ARM_3_0_b126",
    },
    "arm131": {
        "label": "mwccarm b131",
        "badge": "mwccarm-b131.json",
        "exe": "orig/ARM_3_0_b131/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 131 (2007-04-03, Sonic Rush Adventure, "2.0sp1p5"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=131 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b131 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b131/exact_units.json",
        "functions": "config/ARM_3_0_b131/functions.csv",
        "map": "config/ARM_3_0_b131",
    },
    "arm136": {
        "label": "mwccarm b136",
        "badge": "mwccarm-b136.json",
        "exe": "orig/ARM_3_0_b136/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 136 (2007-10-01, "2.0sp2"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=136 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b136 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b136/exact_units.json",
        "functions": "config/ARM_3_0_b136/functions.csv",
        "map": "config/ARM_3_0_b136",
    },
    "arm138": {
        "label": "mwccarm b138",
        "badge": "mwccarm-b138.json",
        "exe": "orig/ARM_3_0_b138/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 138 (2008-04-07, "2.0sp2p3"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=138 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b138 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b138/exact_units.json",
        "functions": "config/ARM_3_0_b138/functions.csv",
        "map": "config/ARM_3_0_b138",
    },
    "arm139": {
        "label": "mwccarm b139",
        "badge": "mwccarm-b139.json",
        "exe": "orig/ARM_3_0_b139/mwccarm.exe",
        # Nintendo DS ARM 3.0 build 139 (2009-05-29, "2.0sp2p4"; tools/mwccarm/builds): b137's units with
        # -DMWCCARM_BUILD=139 (host CW 9.2); the name map, address map and function table are b137's
        # moved to b139 (tools/mwccarm/builds/gen_config.py)
        "units": "config/ARM_3_0_b139/exact_units.json",
        "functions": "config/ARM_3_0_b139/functions.csv",
        "map": "config/ARM_3_0_b139",
    },
    "b87": {
        "label": "mwccps2 b87",
        "badge": "mwccps2-b87.json",
        "exe": "orig/PS2_3_0_1_b87/mwccps2.exe",
        # b95's units with -DMWCCPS2_BUILD=87, built with CodeWarrior for Windows 8.3 (cw83) as
        # b95; the name map, address map and function table are b95's moved to b87
        # (tools/mwccps2/b87/gen_config.py)
        "units": "config/PS2_3_0_1b87/native/exact_units.json",
        "functions": "config/PS2_3_0_1b87/native/functions.csv",
        "fallback": "-DMWCCPS2=1",
        "map": "config/PS2_3_0_1b87/native",
    },
    "b52": {
        "label": "mwccps2 b52",
        "badge": "mwccps2-b52.json",
        "exe": "orig/PS2_3_0_b52/mwccps2.exe",
        "units": f"{B52}/exact_units.json",
        "functions": f"{B52}/functions.csv",
        "dir": B52,
        "addr_name": r"_b52_([0-9A-Fa-f]{8})$",
    },
    "b69": {
        "label": "mwccps2 b69",
        "badge": "mwccps2-b69.json",
        "exe": "orig/PS2_3_0_3_b69/mwccps2.exe",
        "units": f"{B69}/exact_units.json",
        "functions": f"{B69}/functions.csv",
        "dir": B69,
        "addr_name": r"_b69_([0-9A-Fa-f]{8})$",
    },
    "b233": {
        "label": "mwccps2 2.3.3",
        "badge": "mwccps2-b233.json",
        "exe": "orig/PS2_2_3_3/mwccps2.exe",
        # b69's units with -DMWCCPS2_B233=1 (MWCC_CORE_B233); the name map and
        # function table come from the sotn-decomp tree's 2.3.3 work
        "units": f"{B233}/exact_units.json",
        "functions": f"{B233}/functions.csv",
        "dir": B233,
        "addr_name": r"_b233_([0-9A-Fa-f]{8})$",
    },
    "b020123": {
        "label": "mwccps2 3.0.1 020123",
        "badge": "mwccps2-b020123.json",
        "exe": "orig/PS2_3_0_1_020123/mwccps2.exe",
        # b69's units with -DMWCCPS2_B020123=1 (MWCC_CORE_B020123); the name map and
        # function table are 011126's, moved by alignment (tools/mwccps2/b020123/re)
        "units": f"{B020123}/exact_units.json",
        "functions": f"{B020123}/functions.csv",
        "dir": B020123,
        "addr_name": r"_b020123_([0-9A-Fa-f]{8})$",
    },
}
HOSTS = ("cw92", "cw83", "cwpro6", "cwpro53", "cwpro5")


def repo(p):
    return os.path.join(REPO, p)


def wibo():
    if os.environ.get("WIBO"):
        return os.environ["WIBO"]
    path = repo("build/tools/wibo")
    if not os.path.exists(path):
        subprocess.run([sys.executable, repo("tools/download_tool.py"), "wibo", path], check=True)
    return path


def compile_unit(u, cfg, out, compilers, wibo_path):
    """(unit, object path or None, error text)"""
    obj = os.path.join(out, "obj", u["path"].replace("/", "_") + ".obj")
    lib = os.path.join(compilers, "lib")
    args = [a.replace("$LIB", lib) for a in u["args"]]
    host = os.path.join(compilers, u["host"], "mwcc.exe")
    env = dict(os.environ, MWCIncludes="include/libc")

    def run(args):
        if os.path.exists(obj):
            os.remove(obj)
        cmd = [wibo_path, host, "-c", *args, u["path"], "-o", obj]
        p = subprocess.run(cmd, cwd=REPO, env=env, capture_output=True, timeout=900)
        return p.returncode == 0 and os.path.isfile(obj), (p.stdout + p.stderr).decode("latin1")

    ok, err = run(args)
    if not ok and cfg.get("fallback") in args:
        ok, err2 = run([a for a in args if a != cfg["fallback"]])
        if ok:
            print(f"{u['path']}: compiled without {cfg['fallback']}", file=sys.stderr)
    return u, obj if ok else None, err


def names(key, cfg, objects, pe, functions, res):
    """{name: address} for the comparison: proven names win over guesses."""
    if key == "mwccpsp":
        import psp_names

        manual = load_symbols(repo("config/PSP_3_0_1/symbols.manual.txt"))
        symbols = {**psp_names.prove(objects, pe), **manual}
        guessed = psp_names.guess(objects, pe, functions, symbols, res)
        return {**guessed, **symbols}
    if cfg.get("psp_names"):
        import re

        import psp_names
        from match import c_name, functions_of

        # 219's names moved to this build, and our func_XXXXXXXX names (219 addresses) moved
        # through the address map, so the positional guesses never see a 219 address
        moved = load_symbols(repo(os.path.join(cfg["map"], "symbols.txt")))
        hexname = re.compile(r"func_([0-9A-Fa-f]{8})$")
        for o, _ in objects:
            for sym, _, _, _ in functions_of(o):
                n = c_name(sym.name)
                m = hexname.search(n)
                if m and n not in moved and res.amap(int(m.group(1), 16)) is not None:
                    moved[n] = res.amap(int(m.group(1), 16))
        symbols = {**psp_names.prove(objects, pe), **moved}
        guessed = psp_names.guess(objects, pe, functions, symbols, Resolver(r"^$^"))
        return {**guessed, **symbols}
    if "map" in cfg:
        # the research harness's PS2 name map (tools/mwccpsp/sync_sotn.py --ps2)
        return load_symbols(repo(os.path.join(cfg["map"], "symbols.txt")))
    d = repo(cfg["dir"])

    def syms(f):
        p = os.path.join(d, f)
        return load_symbols(p) if os.path.exists(p) else {}

    # tools/mwccps2/b69/build_b69.py's order in the research tree
    symbols = {**syms("symbols.txt"), **syms("symbols.derived.txt"), **syms("symbols.manual.txt")}
    guessed = {k: v for k, v in syms("symbols.guess.txt").items() if k not in symbols}
    own = {k: v for k, v in syms("symbols.guessown.txt").items() if k not in symbols}
    if own:
        placed = set(own.values())
        guessed = {**{k: v for k, v in guessed.items() if v not in placed}, **own}
    taken = set(symbols.values()) | set(guessed.values())
    for k, v in syms("symbols.guess145.txt").items():
        if k not in symbols and k not in guessed and v not in taken:
            guessed[k] = v
    return {**guessed, **symbols}


def measure(key, compilers, wibo_path, jobs, only=()):
    cfg = COMPILERS[key]
    out = repo(os.path.join("build", "exact", key))
    os.makedirs(os.path.join(out, "obj"), exist_ok=True)
    units = json.load(open(repo(cfg["units"])))
    if only:
        units = [u for u in units if u["path"].endswith(tuple(only))]
    for h in {u["host"] for u in units}:
        if not os.path.isfile(os.path.join(compilers, h, "mwcc.exe")):
            raise SystemExit(f"{key}: no {h}/mwcc.exe in {compilers} (--compilers)")
    built, failed = [], []
    with cf.ThreadPoolExecutor(jobs) as ex:
        for u, obj, err in ex.map(lambda u: compile_unit(u, cfg, out, compilers, wibo_path), units):
            if obj:
                built.append((u, obj))
            else:
                failed.append(u["path"])
                print(f"{key}: compile failed: {u['path']}\n{err[-1500:]}", file=sys.stderr)
    built.sort(key=lambda b: os.path.basename(b[1]))
    objects = []
    for u, obj in built:
        o = Object(obj)
        if "dir" in cfg:
            bind_pro6(o)
        objects.append((o, u.get("unit", os.path.basename(u["path"]))))

    pe = PE(repo(cfg["exe"]))
    functions = [(int(r["start"], 16), int(r["size"]), r["unit"]) for r in csv.DictReader(open(repo(cfg["functions"])))]
    amap = None
    if "map" in cfg:
        import ps2_map

        _, amap = ps2_map.ps2_address_map(repo(cfg["map"]))
    res = Resolver(cfg.get("addr_name", r"_([0-9A-Fa-f]{8})$"), amap)
    symbols = names(key, cfg, objects, pe, functions, res)
    rows = compare(objects, symbols, pe, res, check_relocs_pro53 if "dir" in cfg else check_relocs)
    with open(os.path.join(out, "match.csv"), "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["name", "address", "size", "status", "object"])
        for r in sorted(rows, key=lambda r: (r[1], r[0])):
            w.writerow([r[0], f"{r[1]:08x}", r[2], r[3], os.path.basename(r[4])])

    exact = {r[1] for r in rows if r[3] == "match"}
    hit = [(a, n) for a, n, _ in functions if a in exact]
    total_b = sum(n for _, n, _ in functions)
    hit_b = sum(n for _, n in hit)
    return {
        "compiler": key,
        "label": cfg["label"],
        "badge": cfg["badge"],
        "units": len(units),
        "failed": failed,
        "exact_bytes": hit_b,
        "total_bytes": total_b,
        "exact_functions": len(hit),
        "total_functions": len(functions),
        "percent": 100.0 * hit_b / total_b,
    }


def color(pct):
    return (
        "brightgreen"
        if pct >= 90
        else "green"
        if pct >= 75
        else "yellowgreen"
        if pct >= 50
        else "yellow"
        if pct >= 25
        else "orange"
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("compiler", nargs="*", help=f"{', '.join(COMPILERS)} (default: all)")
    ap.add_argument("--compilers", default=os.environ.get("MWCC_COMPILERS", repo("build/mwcc-compilers")))
    ap.add_argument("--json-out", help="write the shields.io endpoint badges here")
    ap.add_argument("-j", type=int, default=min(4, os.cpu_count() or 1))
    ap.add_argument("--unit", action="append", default=[], help="only the units whose path ends with this")
    a = ap.parse_args()
    for key in a.compiler:
        if key not in COMPILERS:
            ap.error(f"unknown compiler {key}: one of {', '.join(COMPILERS)}")
    compilers = os.path.abspath(a.compilers)
    w = wibo()
    failed = False
    for key in a.compiler or list(COMPILERS):
        hosts = {u["host"] for u in json.load(open(repo(COMPILERS[key]["units"])))}
        missing = [h for h in sorted(hosts) if not os.path.isfile(os.path.join(compilers, h, "mwcc.exe"))]
        if missing and not a.compiler:
            # every compiler by default: one whose host compiler is not in --compilers (b95's
            # CodeWarrior 8.3, cw83) is skipped rather than failing the others
            print(f"{COMPILERS[key]['label']:14s} skipped: no {', '.join(missing)} in {compilers}", flush=True)
            continue
        r = measure(key, compilers, w, a.j, a.unit)
        print(
            f"{r['label']:14s} {r['percent']:5.1f}% exact  ({r['exact_bytes'] // 1024}/{r['total_bytes'] // 1024} KB, "
            f"{r['exact_functions']}/{r['total_functions']} functions)"
            + (f"  {len(r['failed'])} of {r['units']} units failed to compile" if r["failed"] else ""),
            flush=True,
        )
        if r["failed"]:
            failed = True
            continue  # no badge from a partial build
        if a.json_out and not a.unit:
            os.makedirs(a.json_out, exist_ok=True)
            badge = {
                "schemaVersion": 1,
                "label": r["label"],
                "message": f"{r['percent']:.1f}% exact",
                "color": color(r["percent"]),
            }
            with open(os.path.join(a.json_out, r["badge"]), "w") as f:
                json.dump(badge, f)
                f.write("\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
