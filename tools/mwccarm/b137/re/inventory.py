#!/usr/bin/env python3
"""The per-file inventory of mwccarm b137: what each of its source files is, how close our
sources are, and which work stream it belongs to.

    inventory.py [--write]

Reads tools/mwccarm/b137/re/best.csv (b137's function table: each function's source file and
its best candidate of ours, near.py), config/ARM_3_0_b137/symbols.txt (how each address got its
name) and build/exact/arm137/match.csv (exact.py arm137: run it first). Prints the tables in
Markdown; --write replaces the generated part of tools/mwccarm/b137/INVENTORY.md (between the
`<!-- inventory -->` markers).

A b137 source file is a name in an assert string (functions.py) or the file of ours whose
functions are placed in it; functions between two of the same file inherit it. Per file:

  verbatim       bytes of functions whose bytes discover.py found (cw92, relocations masked)
  similar        bytes of functions whose best function of ours shares at least 60% of its
                 6-grams of mnemonics (near.py's score), verbatim ones included
  nearest        the file of ours most of the scoring bytes (score >= 0.4) point at
  class          verbatim (verbatim >= 50%), near-verbatim (similar >= 40%), reworked
                 (score >= 0.4 for >= 20%), or new
"""

import argparse
import collections
import csv
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
DOC = os.path.join(os.path.dirname(HERE), "INVENTORY.md")
MARK = "<!-- inventory -->"

# work streams (INVENTORY.md): the first pattern that matches a file name decides
STREAMS = [
    (
        "A driver",
        r"^(CL|CW|Option|Parameter|Arguments|Help|Files|FileHandles|MsDos|Generic|Mem|Memory|Resource|"
        r"Resources|String|TextUtils|Utils|IO|ParserErrors|ParserFace|ParserHelpers|ToolHelpers|Targets|Projects|"
        r"MacSpecs|MacFileTypes|WarningHelpers|ClientGlue|DropInCompilerLinkerPrivate|COSToolsCLT|"
        r"ELF_Lib_Import|BuildAgent|cobraError|DumpUtils|CompilerTools|OptimizerHelpers|cc-|CCompiler|ELFImportGlue|"
        r"CLPluginAPI|StaticParserGlue)",
    ),
    (
        "A library",
        r"^([a-z_0-9]+\.(c|cpp)|ExceptionX86\.cpp|LongLongx86\.c|excrtl\.cpp|"
        r"exchand\.cpp|NMWException\.cpp|ThreadLocalData\.c)$",
    ),
    (
        "B front end",
        r"^C(ABI|Browse|Class|Decl|Error|Exception|Expr\.|Expr2|ExprConvMatch|Func|Init|Inline|Int64|"
        r"Library|Mangler|MemberPointer|Parser|Prec|Prep|RTTI|Scope|Template|ObjC|SOM)",
    ),
    (
        "C middle layer and optimizer",
        r"^(C(MiddleLayer|IRStream|CallGraph|ExprGen|ExprTools|TypeTools|IRTransform|"
        r"Optimizer)|COptimizer|Iro|IRO|IrOptimizer|IRFlowgraph|LoopDetection|CleanUpIR|CodeMotion|Alias\.c|"
        r"ValueNumbering|UseDefChains|VectorArraysToRegs|StructMoves|LoadDeletion|BitVectors)",
    ),
    ("E object file and debug info", r"^(DWARF|ObjGen|ELF|BE_|Exceptions\.c|SourceText)"),
    ("D ARM back end", r"."),
]


def stream_of(f):
    for name, pat in STREAMS:
        if re.match(pat, f):
            return name
    return "?"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    rows = list(csv.DictReader(open(os.path.join(HERE, "best.csv"))))
    how = {}
    for line in open(os.path.join(REPO, "config", "ARM_3_0_b137", "symbols.txt")):
        m = re.match(r"\s*(\S+)\s*=\s*0x([0-9A-Fa-f]+);\s*//\s*(\w+)", line)
        if m:
            how.setdefault(int(m.group(2), 16), m.group(3))
    exact = set()
    mp = os.path.join(REPO, "build", "exact", "arm137", "match.csv")
    if os.path.exists(mp):
        exact = {int(r["address"], 16) for r in csv.DictReader(open(mp)) if r["status"] == "match"}
    per = collections.defaultdict(lambda: collections.Counter())
    near_of = collections.defaultdict(collections.Counter)
    for r in rows:
        f = r["unit"] or "(no source file)"
        a_ = int(r["start"], 16)
        n = int(r["size"])
        sc = float(r["score"])
        c = per[f]
        c["functions"] += 1
        c["bytes"] += n
        if how.get(a_) in ("found", "manual") or a_ in exact:
            c["verbatim"] += n
        if a_ in how:
            c["named"] += n
        if a_ in exact:
            c["exact"] += n
        if sc >= 0.6 or how.get(a_) == "found":
            c["similar"] += n
        if sc >= 0.4:
            c["scoring"] += n
            near_of[f][r["our_unit"]] += n
    out = []
    tot = collections.Counter()
    for c in per.values():
        tot.update(c)
    out.append(
        f"b137: {tot['functions']} functions, {tot['bytes'] // 1024} KB. Named {tot['named'] // 1024} KB, "
        f"verbatim {tot['verbatim'] // 1024} KB, similar {tot['similar'] // 1024} KB, exact "
        f"{tot['exact'] // 1024} KB. "
        f"{sum(1 for f in per if f != '(no source file)')} source files.\n"
    )
    by_stream = collections.defaultdict(list)
    for f, c in per.items():
        by_stream["(none)" if f == "(no source file)" else stream_of(f)].append((f, c))
    out.append("| stream | files | functions | KB | verbatim KB | similar KB | exact KB |")
    out.append("|---|---:|---:|---:|---:|---:|---:|")
    for s in sorted(by_stream):
        fs = by_stream[s]
        c = collections.Counter()
        for _, x in fs:
            c.update(x)
        out.append(
            f"| {s} | {len(fs)} | {c['functions']} | {c['bytes'] // 1024} | {c['verbatim'] // 1024} | "
            f"{c['similar'] // 1024} | {c['exact'] // 1024} |"
        )
    for s in sorted(by_stream):
        out.append(f"\n### {s}\n")
        out.append("| b137 file | functions | bytes | verbatim | similar | exact | nearest of ours | class |")
        out.append("|---|---:|---:|---:|---:|---:|---|---|")
        for f, c in sorted(by_stream[s], key=lambda x: -x[1]["bytes"]):
            b = c["bytes"] or 1
            nb = near_of[f].most_common(1)
            nearest = nb[0][0] if nb else ""
            if c["verbatim"] >= 0.5 * b:
                cls = "verbatim"
            elif c["similar"] >= 0.4 * b:
                cls = "near-verbatim"
            elif c["scoring"] >= 0.2 * b:
                cls = "reworked"
            else:
                cls = "new"
            if f == "(no source file)":
                cls = ""
            out.append(
                f"| {f} | {c['functions']} | {c['bytes']} | {100 * c['verbatim'] // b}% | "
                f"{100 * c['similar'] // b}% | {100 * c['exact'] // b}% | {nearest} | {cls} |"
            )
    text = "\n".join(out) + "\n"
    if a.write:
        doc = open(DOC).read()
        i = doc.index(MARK)
        j = doc.index(MARK, i + len(MARK))
        open(DOC, "w").write(doc[: i + len(MARK)] + "\n" + text + doc[j:])
        print(f"wrote {os.path.relpath(DOC, REPO)}")
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
