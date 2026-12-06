#!/usr/bin/env python3
"""2.3.3 names read from the relocation slots of byte-matching functions.

    derive.py [--write]

Run after `tools/exact/exact.py b233` (it reads build/exact/b233/obj). For every function of ours
whose bytes (relocation slots masked) equal 2.3.3's at the address its name has, each relocation
to a named target says where that target is in 2.3.3: a call's destination, a global's or a unit
static's address (a unit's `__b69sec.bss` + offset: the section's base). Prints the names that no
name source places yet and every source agrees on, the names whose placement the slots contradict,
and with --write adds the new ones to symbols.derived.txt (in address order).

Only unanimous readings are taken; a name read from a single relocation of a single function is
taken too (a call or a load of exactly that symbol), since a wrong one can only fail to match.
"""

import argparse
import collections
import csv
import json
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2"))
import exact  # noqa: E402
from coff import REL_DIR32, Object, bind_pro6  # noqa: E402
from match import Resolver, c_name, functions_of, pattern  # noqa: E402
from pe import PE  # noqa: E402

B233 = os.path.join(REPO, "tools", "mwccps2", "b233")


def load(key="b233"):
    cfg = exact.COMPILERS[key]
    out = os.path.join(REPO, "build", "exact", key)
    objects = []
    for u in json.load(open(os.path.join(REPO, cfg["units"]))):
        obj = os.path.join(out, "obj", u["path"].replace("/", "_") + ".obj")
        if os.path.isfile(obj):
            o = Object(obj)
            bind_pro6(o)
            objects.append((o, u.get("unit", os.path.basename(u["path"]))))
    pe = PE(os.path.join(REPO, cfg["exe"]))
    functions = [
        (int(r["start"], 16), int(r["size"]), r["unit"])
        for r in csv.DictReader(open(os.path.join(REPO, cfg["functions"])))
    ]
    res = Resolver(cfg["addr_name"])
    symbols = exact.names(key, cfg, objects, pe, functions, res)
    return cfg, objects, pe, functions, res, symbols


def text_of(pe):
    _, tva, tvs, traw, _ = pe.section(".text")
    return bytes(pe.data[traw : traw + tvs]), pe.base + tva


def placed(objects, symbols, res, text, lo):
    """(o, unit, sym, sec, start, end, addr, body, relocs, same) for every function of ours with an address."""
    for o, unit in objects:
        for sym, sec, start, end in functions_of(o):
            name = c_name(sym.name)
            key = f"{unit}/{name}" if sym.cls == 3 else name
            addr = symbols.get(key, symbols.get(name))
            if addr is None:
                addr = res.original_address(name, {})
            if addr is None or not lo <= addr < lo + len(text):
                continue
            s = o.section(sec)
            body = s.data[start:end].rstrip(b"\x90")
            relocs = [(off - start, si, typ) for off, si, typ in s.relocs if start <= off < start + len(body)]
            masked = {r + k for r, _, _ in relocs for k in range(4)}
            seg = text[addr - lo : addr - lo + len(body)]
            same = len(seg) == len(body) and pattern(body, masked).fullmatch(seg) is not None
            yield o, unit, sym, s, start, addr, body, relocs, seg, same


def is_anon(o, t):
    return t.name.startswith((".", "$", "@", "??_C")) or (
        t.defined and t.value == 0 and o.section(t.section).name == t.name
    )


def target_key(o, unit, t):
    name = c_name(t.name)
    own = t.cls == 3
    return f"{unit}/{name}" if own else name, name, own or t.defined


def read_target(s, start, off, typ, seg, addr):
    addend = struct.unpack_from("<i", s.data, start + off)[0]
    if typ == REL_DIR32:
        return (struct.unpack_from("<I", seg, off)[0] - addend) & 0xFFFFFFFF
    return (addr + off + 4 + struct.unpack_from("<i", seg, off)[0] - addend) & 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true", help="add the new names to symbols.derived.txt")
    ap.add_argument(
        "--fix",
        action="store_true",
        help="also re-place the contradicted names (but a function that matches where it is)",
    )
    a = ap.parse_args()
    cfg, objects, pe, functions, res, symbols = load()
    text, lo = text_of(pe)
    votes = collections.defaultdict(collections.Counter)
    plain = {}
    for o, unit, sym, s, start, addr, body, relocs, seg, same in placed(objects, symbols, res, text, lo):
        if not same:
            continue
        for off, si, typ in relocs:
            t = o.symbols[si]
            if is_anon(o, t):
                continue
            key, name, own = target_key(o, unit, t)
            votes[key][read_target(s, start, off, typ, seg, addr)] += 1
            plain[key] = (name, unit if own else None)
    new, bad = {}, []
    for key, c in sorted(votes.items()):
        name, unit = plain[key]
        have = res.original_address(name, symbols, unit)
        if have is None:
            have = symbols.get(key)
        if len(c) > 1:
            print(f"ambiguous {key}: {', '.join(f'{v:#x}x{n}' for v, n in c.most_common())}", file=sys.stderr)
            continue
        (v,) = c
        if have is None:
            new[key] = v
        elif have != v:
            bad.append((key, have, v, c[v]))
    for key, have, v, n in bad:
        print(f"contradicted {key}: placed {have:#x}, slots say {v:#x} ({n})")
    taken = collections.defaultdict(list)
    for k, v in symbols.items():
        taken[v].append(k)
    for key, v in sorted(new.items(), key=lambda kv: kv[1]):
        also = f"  (also {', '.join(taken[v])})" if v in taken else ""
        print(f"new {key} = {v:#010x}{also}")
    print(f"{len(new)} new, {len(bad)} contradicted", file=sys.stderr)
    if a.fix:
        matching = {
            r["name"]
            for r in csv.DictReader(open(os.path.join(REPO, "build", "exact", "b233", "match.csv")))
            if r["status"] == "match"
        }
        manual = exact.load_symbols(os.path.join(B233, "symbols.manual.txt"))
        for key, have, v, n in bad:
            if key in matching or key in manual:
                print(f"kept {key} at {have:#x}", file=sys.stderr)
            else:
                new[key] = v
    if (a.write or a.fix) and new:
        path = os.path.join(B233, "symbols.derived.txt")
        lines = open(path).read().splitlines()
        done = set()
        for i, ln in enumerate(lines):
            m = re.match(r"([^\s=]+)\s*=", ln)
            if m and m.group(1) in new:
                lines[i] = f"{m.group(1)} = 0x{new[m.group(1)]:08X}; // re/derive.py"
                done.add(m.group(1))
        for k, v in sorted(new.items(), key=lambda kv: kv[1]):
            if k not in done:
                lines.append(f"{k} = 0x{v:08X}; // re/derive.py")
        open(path, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
