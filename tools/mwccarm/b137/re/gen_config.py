#!/usr/bin/env python3
"""Write config/ARM_3_0_b137/ (the exact tool's and the native build's view of b137) from what
discover.py and near.py found.

    gen_config.py

Inputs (tools/mwccarm/b137/re/):
  found.txt   our functions placed in b137 by their bytes (discover.py)
  refs.txt    the names their relocation slots point at (discover.py)
  harvest.txt names read from aligned instructions of placed functions (harvest.py)
  near.txt    our functions paired by the shape of their code (near.py)
  best.csv    b137's function table with each function's source file (near.py: assert strings,
              placed functions, filled between two functions of the same file)
  manual.txt  hand-placed names (wins over everything), if present

Outputs (config/ARM_3_0_b137/):
  functions.csv     start,size,unit of b137's functions (unit: b137's source file, where known)
  symbols.txt       name = b137 address: manual, then found, refs, harvest and near (a name an
                    earlier source has is not taken again, nor by near an address)
  addrmap.csv       PSP 219 -> b137 for the func_XXXXXXXX/data_XXXXXXXX names our sources use
                    (psp,ps2,votes,other: tools/mwccps2/ps2_map.py's columns)
  exact_units.json  PSP 219's units that have a function in symbols.txt, compiled as ARM
                    (-DMWCCARM=1 -DMWCCARM_BUILD=137 on top of 219's flags; the MIPS back end,
                    src/psp/backend, is left out but
                    for SHARED_BACKEND), and the CodeWarrior 9.2 library units (MSL,
                    runtime) of PS2 b198's list that have one, as b198 compiles them, and every
                    unit under src/arm/ (arm_units)
"""

import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
from match import load_symbols  # noqa: E402

DST = os.path.join(REPO, "config", "ARM_3_0_b137")
PSP_UNITS = os.path.join(REPO, "config", "PSP_3_0_1", "exact_units.json")
B198_UNITS = os.path.join(REPO, "config", "PS2_3_0_1b198", "native", "exact_units.json")
PSPNAME = re.compile(r"^(?:.*/)?(?:func|data)_([0-9A-Fa-f]{8})$")
ARM_DEFS = ["-DMWCCARM=1", "-DMWCCARM_BUILD=137"]
# MIPS back-end files b137 keeps (near-verbatim), compiled with guarded edits as the front end is
# units of ours whose b137 file is its own, under src/arm/ (left out so a name is placed once)
# (the PSP driver glue that src/arm/driver replaces whole: cc-arm.c, cc-arm-mw.c, ParserGlue-arm.c)
REPLACED = {
    "src/compiler/backend/PCodeInfo.c",
    "src/compiler/backend/InlineAsm.c",  # src/arm/backend/InlineAsm.c
    "src/compiler/frontend/CMangler.c",  # src/arm/frontend/CManglerIA64.c
    "src/compiler/frontend/CPrepTokenizer.c",  # b137: CPrepScanner.cpp, CPrepLexer.c and CPrep.c's lex layer
    "src/compiler/frontend/CPreprocess.c",  # b137: CPreprocessor.c
    "src/compiler/backend/SpillCode.c",  # src/arm/backend/xSpill.c
    "src/compiler/optimizer/Alias.c",  # src/arm/backend/Alias.c
    "src/compiler/optimizer/LoopDetection.c",  # src/arm/backend/LoopDetection.c
    "src/compiler/optimizer/UseDefChains.c",  # src/arm/backend/UseDefChains.c
    "src/compiler/optimizer/ValueNumbering.c",  # src/arm/backend/ValueNumbering.c
    "src/compiler/optimizer/CodeMotion.c",  # src/arm/backend/CodeMotion.c (b137 0x507D70..)
    "src/psp/driver/cc-psp.c",
    "src/psp/driver/cc-psp-mw.c",
    "src/psp/driver/ParserGlue-psp.c",
}
SHARED_BACKEND = {"src/psp/backend/CMachine.c"}  # RegClasses.c: b137 has its own (src/arm/backend)
# b137's front end inlines nothing: its header inline functions are called and emitted out of line
# (CInt64_IsZero, CInt64_IsNegative), and CInt64_Neg calls CInt64_Add in the same file
FRONTEND = ("src/compiler/frontend/", "src/arm/frontend/")


# b137's back end inlines only what is declared inline: it calls its small functions out of line
# (is_rotated_imm8, obtain_nonvolatile_register, PCode.c's helpers)
BACKEND = ("src/compiler/backend/", "src/psp/backend/", "src/arm/backend/", "src/arm/obj/")


def inline_of(path, default):
    if path.startswith(FRONTEND):
        return "off"
    if path.startswith(BACKEND):
        return "on"
    return default


# b137's optimizer inlines nothing automatically: Bv_Clear calls memset and Bv_AllocVector calls
# Bv_Clear. IroLoop.c, IroAggregateAssignment.c and IROUseDef301.c still expand their static
# inline helpers (PushElm, FreeElms, IterNext, MarkDependsReached), so those keep 219's setting.
OPTIMIZER = ("src/compiler/optimizer/", "src/psp/optimizer/", "src/arm/middle/")
# ExpandIR3.c has no intrinsics either: it calls strcmp
BACKEND_NOINTRINSICS = ("src/arm/backend/ExpandIR3.c",)
OPTIMIZER_INLINE = ("/IroLoop.c", "/IroAggregateAssignment.c", "/IROUseDef301.c")


def optimizer_args(path, args):
    """an optimizer unit's args: no intrinsics (CIRStream_WriteString calls strlen), and -inline off
    where b137 inlines nothing"""
    if path.startswith(FRONTEND):
        # the front end calls strcmp and strlen too (CManglerIA64.c, CMangler_GetOperator)
        return [args[0], "-opt", "nointrinsics", *args[1:]]
    if path.startswith(BACKEND_NOINTRINSICS):
        return [args[0], "-opt", "nointrinsics", *args[1:]]
    if not path.startswith(OPTIMIZER):
        return args
    args = [args[0], "-opt", "nointrinsics", *args[1:]]
    if path.endswith(OPTIMIZER_INLINE) or "-inline" not in args:
        return args
    i = args.index("-inline") + 1
    return [*args[:i], "off", *args[i + 1 :]]


def load(name):
    p = os.path.join(HERE, name)
    return load_symbols(p) if os.path.exists(p) else {}


# src/arm units built with the flags of their PSP 219 counterpart (the optimization flags up to -enum)
COUNTERPART = {
    "src/arm/driver/cc-arm.c": "src/psp/driver/cc-psp.c",
    "src/arm/driver/cc-arm-mw.c": "src/psp/driver/cc-psp-mw.c",
    "src/arm/driver/ParserGlue-arm.c": "src/psp/driver/ParserGlue-psp.c",
    "src/arm/driver/CCompilerARM.c": "src/psp/driver/CCompilerPSP.c",
}


# units b137 built without intrinsic expansion: they call strlen, strcpy and memcpy
NOINTRINSICS = {
    "src/driver/COSToolsCLT.c",
    "src/arm/obj/ELFgen.c",
    "src/arm/obj/ObjGen.c",
    "src/arm/driver/CCompilerARM.c",
}


def arm_units():
    """Every unit under src/arm/ (b137's own files: the work streams of INVENTORY.md add them there),
    with PSP 219's flags plus the ARM defines; the driver inlines as 219's driver does. A unit in
    COUNTERPART takes its PSP counterpart's optimization flags."""
    psp = {u["path"]: u["args"] for u in json.load(open(PSP_UNITS))}
    out = []
    root = os.path.join(REPO, "src", "arm")
    for d, _, files in sorted(os.walk(root)):
        for f in sorted(files):
            if not f.endswith((".c", ".cpp")):
                continue
            path = os.path.relpath(os.path.join(d, f), REPO).replace(os.sep, "/")
            inline = inline_of(path, "auto" if "/driver/" in path else "auto,deferred")
            rel = os.path.relpath(d, REPO).replace(os.sep, "/")
            args = ["-O4,p", "-inline", inline, "-sym", "on", "-Cpp_exceptions", "off", "-enum", "min"]
            if COUNTERPART.get(path) in psp:
                theirs = psp[COUNTERPART[path]]
                args = theirs[: theirs.index("-enum") + 2]
            args += ["-DVERSION=4", "-DMWCCPSP=1", *ARM_DEFS, f"-I{rel}", "-Iinclude", "-i-", "-Iinclude/libc"]
            args = optimizer_args(path, args)
            out.append({"path": path, "host": "cw92", "args": args})
    return out


def main():
    rows = list(csv.DictReader(open(os.path.join(HERE, "best.csv"))))
    starts = {int(r["start"], 16) for r in rows}
    symbols, taken, how = {}, {}, {}
    # drop.txt: names the byte search places wrongly (same bytes, other references), left out
    p = os.path.join(HERE, "drop.txt")
    drop = {l.split("//")[0].strip() for l in open(p)} - {""} if os.path.exists(p) else set()
    for src in ("manual.txt", "found.txt", "refs.txt", "harvest.txt", "near.txt"):
        for k, a in load(src).items():
            # an address takes a second name only from the byte evidence (aliases), never from near or harvest
            if k in symbols or k in drop or (a in taken and src in ("harvest.txt", "near.txt")):
                continue
            symbols[k] = a
            taken.setdefault(a, k)
            how[k] = src[:-4]
    os.makedirs(DST, exist_ok=True)
    with open(os.path.join(DST, "symbols.txt"), "w") as f:
        f.write(
            "// mwccarm 3.0 b137 addresses of the names the sources use (tools/mwccarm/b137/re/gen_config.py):\n"
            "// found by their bytes, read from relocations, or paired by the shape of their code\n"
        )
        for k, a in sorted(symbols.items(), key=lambda x: (x[1], x[0])):
            f.write(f"{k} = 0x{a:08X}; // {how[k]}\n")
    with open(os.path.join(DST, "functions.csv"), "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["start", "size", "unit"])
        for r in rows:
            w.writerow([r["start"], r["size"], r["unit"]])
    amap = {}
    for k, a in symbols.items():
        m = PSPNAME.match(k)
        if m:
            amap[int(m.group(1), 16)] = a
    with open(os.path.join(DST, "addrmap.csv"), "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["psp", "ps2", "votes", "other"])
        for p, a in sorted(amap.items()):
            w.writerow([f"{p:08x}", f"{a:08x}", 1, 0])
    # units with a function in the map: a static is written Unit.c/name, a global by its name
    from coff import Object
    from match import c_name, functions_of

    units = []
    lib = [("msl92", u) for u in json.load(open(B198_UNITS)) if u["path"].startswith(("src/msl/", "src/runtime/"))]
    for set_name, u in [("psp219", u) for u in json.load(open(PSP_UNITS))] + lib:
        if u["path"] in REPLACED or (u["path"].startswith("src/psp/backend/") and u["path"] not in SHARED_BACKEND):
            continue
        obj = os.path.join(REPO, "build", "arm137", "re", set_name, "obj", u["path"].replace("/", "_") + ".obj")
        if not os.path.isfile(obj):
            continue
        un = u.get("unit", os.path.basename(u["path"]))
        o = Object(obj)
        keys = {f"{un}/{c_name(s.name)}" if s.cls == 3 else c_name(s.name) for s, _, _, _ in functions_of(o)}
        if any(symbols.get(k) in starts for k in keys) and set_name == "msl92":
            units.append(u)
        elif any(symbols.get(k) in starts for k in keys):
            args = [
                *u["args"][: u["args"].index("-DMWCCPSP=1") + 1],
                *ARM_DEFS,
                *u["args"][u["args"].index("-DMWCCPSP=1") + 1 :],
            ]
            if "-inline" in args:
                i = args.index("-inline") + 1
                args[i] = inline_of(u["path"], args[i])
            units.append(dict(u, args=optimizer_args(u["path"], args)))
    units += arm_units()
    for u in units:
        if u["path"] in NOINTRINSICS:
            u["args"] = [u["args"][0], "-opt", "nointrinsics", *u["args"][1:]]
    with open(os.path.join(DST, "exact_units.json"), "w") as f:
        json.dump(units, f, indent=1)
        f.write("\n")
    named = {a for a in symbols.values() if a in starts}
    nb = sum(int(r["size"]) for r in rows if int(r["start"], 16) in named)
    tb = sum(int(r["size"]) for r in rows)
    lab = [r for r in rows if r["unit"]]
    print(
        f"symbols.txt: {len(symbols)} names, {len(named)} of {len(rows)} functions named "
        f"({nb // 1024} of {tb // 1024} KB); {len(lab)} functions with a source file "
        f"({sum(int(r['size']) for r in lab) // 1024} KB); addrmap {len(amap)}; {len(units)} units"
    )


if __name__ == "__main__":
    main()
