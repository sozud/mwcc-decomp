#!/usr/bin/env python3
"""Place callees from the calls of placed functions that do not match yet.

    harvest.py [--write]

Run after `tools/exact/exact.py b233`. For every placed function of ours whose bytes differ from
2.3.3's, its direct calls (in order) are paired with the original's when both make the same
number of calls and every callee both already place agrees; each pair votes the original's
target for our callee. A callee no name source places, with every vote for one address (at a
function start of functions.csv, not already a name's), is printed and with --write recorded in
symbols.derived.txt. exact.py still has to match each one.
"""

import argparse
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import capstone  # noqa: E402
import derive  # noqa: E402
from coff import REL_DIR32  # noqa: E402


def their_calls(code, addr):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []
    for ins in md.disasm(code, addr):
        if ins.mnemonic == "call" and ins.bytes[0] == 0xE8:
            out.append((ins.address - addr, int(ins.op_str, 16)))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    cfg, objects, pe, functions, res, symbols = derive.load()
    text, lo = derive.text_of(pe)
    starts = {s: n for s, n, _ in functions}
    taken = set(symbols.values())
    votes = collections.defaultdict(collections.Counter)
    for o, unit, sym, s, start, addr, body, relocs, seg, same in derive.placed(objects, symbols, res, text, lo):
        if same or addr not in starts:
            continue
        ours = []
        for off, si, typ in relocs:
            if typ == REL_DIR32 or off < 1 or body[off - 1] != 0xE8:
                continue
            t = o.symbols[si]
            if derive.is_anon(o, t):
                continue
            key, name, own = derive.target_key(o, unit, t)
            have = res.original_address(name, symbols, unit if own else None)
            ours.append((key, have))
        code = pe.read(addr, starts[addr])
        theirs = their_calls(code, addr)
        if not ours or len(ours) != len(theirs):
            continue
        if any(h is not None and h != t for (_, h), (_, t) in zip(ours, theirs)):
            continue
        if not any(h is not None for _, h in ours):
            continue  # no anchor: the pairing is a guess
        for (key, h), (_, t) in zip(ours, theirs):
            if h is None:
                votes[key][t] += 1
    new = {}
    for key, c in sorted(votes.items()):
        if len(c) != 1:
            print(f"ambiguous {key}: {dict(c)}", file=sys.stderr)
            continue
        (v,) = c
        if v not in starts or v in taken:
            continue
        new[key] = v
    byaddr = collections.Counter(new.values())
    new = {k: v for k, v in new.items() if byaddr[v] == 1}
    for k, v in sorted(new.items(), key=lambda kv: kv[1]):
        print(f"{k} = {v:#010x} ({sum(votes[k].values())})")
    print(f"{len(new)} placed", file=sys.stderr)
    if a.write and new:
        path = os.path.join(derive.B233, "symbols.derived.txt")
        lines = open(path).read().splitlines()
        have = {m.group(1) for ln in lines for m in [re.match(r"([^\s=]+)\s*=", ln)] if m}
        lines += [
            f"{k} = 0x{v:08X}; // re/harvest.py" for k, v in sorted(new.items(), key=lambda kv: kv[1]) if k not in have
        ]
        open(path, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
