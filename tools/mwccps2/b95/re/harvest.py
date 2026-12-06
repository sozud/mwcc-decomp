#!/usr/bin/env python3
"""Read b95 addresses of names from functions that are placed but not byte-identical.

    harvest.py [--min-votes 2] [--share 0.8]

For every function of ours that has a b95 address (config/PS2_3_0_1b95/native/symbols.txt), our
instructions (build/exact/b95/obj, CW 8.3) and the original's are aligned (difflib over the
mnemonics with operands' addresses masked). In an aligned pair of identical length and mnemonic,
each relocation slot of ours lines up with the same bytes of theirs: a DIR32 slot holds
target + addend there, a REL32 slot the displacement. Every such observation is a vote for the
target name's b95 address; a name gets the address --share of its votes agree on (with at least
--min-votes votes, or one vote from a run of at least 4 aligned instructions).

Writes harvest.txt (`name = 0xADDR; // votes/total`); gen_config.py reads it below refs.txt.
"""

import argparse
import collections
import csv
import difflib
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from coff import REL_DIR32, REL_REL32, Object  # noqa: E402
from match import c_name, functions_of, load_symbols  # noqa: E402
from pe import PE  # noqa: E402

CFG = os.path.join(REPO, "config", "PS2_3_0_1b95", "native")
EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
OBJ = os.path.join(REPO, "build", "exact", "b95", "obj")
ADDR = re.compile(r"\b(?:0x[0-9a-f]+|\d+)\b")
REG = re.compile(r"\b(?:e?[abcd]x|[abcd][lh]|e?[sd]i|e?[sb]p)\b")


def shape(ins):
    # registers masked too: CW 8.3 allocates them differently from what our source gets
    return ins.mnemonic + " " + REG.sub("R", ADDR.sub("N", ins.op_str))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--min-votes", type=int, default=2)
    ap.add_argument("--share", type=float, default=0.8)
    a = ap.parse_args()
    syms = load_symbols(os.path.join(CFG, "symbols.txt"))
    rows = [(int(r["start"], 16), int(r["size"])) for r in csv.DictReader(open(os.path.join(CFG, "functions.csv")))]
    size_of = dict(rows)
    pe = PE(EXE)
    units = json.load(open(os.path.join(CFG, "exact_units.json")))
    unit_of = {u["path"].replace("/", "_") + ".obj": u.get("unit", os.path.basename(u["path"])) for u in units}
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    votes = collections.defaultdict(collections.Counter)
    whole = set()
    nfun = 0
    for f in sorted(os.listdir(OBJ)):
        if not f.endswith(".obj"):
            continue
        o = Object(os.path.join(OBJ, f))
        un = unit_of.get(f, f)
        for s, sec, start, end in functions_of(o):
            name = c_name(s.name)
            key = f"{un}/{name}" if s.cls == 3 else name
            addr = syms.get(key, syms.get(name) if s.cls != 3 else None)
            if addr is None or addr not in size_of:
                continue
            sc = o.section(sec)
            data = sc.data[start:end]
            rel = {}
            for off, si, typ in sc.relocs:
                if start <= off < end:
                    t = o.symbols[si]
                    if t.name.startswith((".", "$", "@", "??_C")) or (
                        t.defined and t.value == 0 and o.section(t.section).name == t.name
                    ):
                        continue
                    tn = c_name(t.name)
                    rel[off - start] = (
                        f"{un}/{tn}" if t.cls == 3 else tn,
                        typ,
                        struct.unpack_from("<i", data, off - start)[0],
                    )
            if not rel:
                continue
            theirs_code = pe.read(addr, size_of[addr])
            mine = list(md.disasm(data, 0))
            theirs = list(md.disasm(theirs_code, addr))
            sm = difflib.SequenceMatcher(None, [shape(i) for i in mine], [shape(i) for i in theirs], autojunk=False)
            nfun += 1
            all_equal = sm.ratio() == 1.0
            pairs = [(mine[i + k], theirs[j + k]) for i, j, n in sm.get_matching_blocks() for k in range(n)]
            strong_ids = {id(mine[i + k]) for i, j, n in sm.get_matching_blocks() if n >= 4 for k in range(n)}
            # an instruction difflib left unaligned (CW 8.3 schedules differently) still pairs when
            # its shape occurs exactly once on each side
            done = {id(m) for m, _ in pairs}
            cm = collections.Counter(shape(x) for x in mine)
            ct = collections.Counter(shape(x) for x in theirs)
            only_t = {shape(x): x for x in theirs if ct[shape(x)] == 1}
            for x in mine:
                sh = shape(x)
                if id(x) not in done and cm[sh] == 1 and sh in only_t and "N" in sh:
                    pairs.append((x, only_t[sh]))
            for mi, ti in pairs:
                if mi.size != ti.size:
                    continue
                for off in range(mi.address, mi.address + mi.size):
                    if off not in rel or off + 4 > mi.address + mi.size:
                        continue
                    tname, typ, addend = rel[off]
                    slot = struct.unpack_from("<I", theirs_code, ti.address - addr + off - mi.address)[0]
                    if typ == REL_DIR32:
                        t = (slot - addend) & 0xFFFFFFFF
                    elif typ == REL_REL32:
                        t = (
                            ti.address
                            + off
                            - mi.address
                            + 4
                            + struct.unpack_from("<i", theirs_code, ti.address - addr + off - mi.address)[0]
                            - addend
                        ) & 0xFFFFFFFF
                    else:
                        continue
                    votes[tname][t] += 1
                    if all_equal or id(mi) in strong_ids:
                        # one observation suffices inside a run of >= 4 aligned instructions
                        whole.add((tname, t))
    out = {}
    for name, c in votes.items():
        best, n = c.most_common(1)[0]
        tot = sum(c.values())
        if n >= a.share * tot and (n >= a.min_votes or (name, best) in whole):
            out[name] = (best, n, tot)
    with open(os.path.join(HERE, "harvest.txt"), "w") as fh:
        fh.write("// b95 addresses read from aligned instructions of placed functions (harvest.py)\n")
        for name, (ad, n, tot) in sorted(out.items(), key=lambda x: x[1][0]):
            fh.write(f"{name} = 0x{ad:08X}; // {n}/{tot}\n")
    new = sum(1 for k in out if k not in syms)
    diff = sum(1 for k, v in out.items() if k in syms and syms[k] != v[0])
    print(f"{nfun} functions aligned; {len(out)} names ({new} new, {diff} disagree with the map)")


if __name__ == "__main__":
    main()
