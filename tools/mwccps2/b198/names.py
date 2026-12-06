#!/usr/bin/env python3
"""Give config/PS2_3_0_1b198/symbols.txt the names this tree's b198 objects use.

    names.py [--write]

symbols.txt describes the original for the split (each symbol's section, address, type and size), and the split
objects carry its names. objdiff pairs a compiled function with the original's by name, and the relocation check
resolves a compiled object's references through it, so its names have to be the ones the sources use. This finds
them as tools/exact does: it reads the objects `tools/exact/exact.py b198` compiled (build/exact/b198/obj) and
places each function they define, and each symbol they refer to, with the same resolver (config/PS2_3_0_1b198/native's
name and address maps). An address that gets a name that way takes it; the others keep the name they have.

It also gives each function tools/exact finds exact its compiled length, and adds the ones symbols.txt has no start
for (see extents()), and places the data names the objects reach that symbols.txt has no line for (see unplaced()).
Without --write it prints what would change.
"""

import argparse
import collections
import csv
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT / "tools" / "exact"), str(ROOT / "tools" / "mwccpsp"), str(ROOT / "tools" / "mwccps2")]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import b198  # noqa: E402
import exact  # noqa: E402
import ps2_map  # noqa: E402
from coff import Object  # noqa: E402
from match import Resolver, c_name, load_symbols  # noqa: E402

SYMBOLS = ROOT / "config" / "PS2_3_0_1b198" / "symbols.txt"
LINE = re.compile(r"^(\S+) = (\.\w+):0x([0-9A-Fa-f]+);(.*)$")


def compiled_names():
    """{address: {(object symbol name, static, defined)}} for what the b198 objects define or refer to."""
    cfg = exact.COMPILERS["b198"]
    symbols = load_symbols(ROOT / cfg["map"] / "symbols.txt")
    _, amap = ps2_map.ps2_address_map(str(ROOT / cfg["map"]))
    res = Resolver(cfg.get("addr_name", r"_([0-9A-Fa-f]{8})$"), amap)
    found = collections.defaultdict(set)
    objects = sorted((ROOT / "build" / "exact" / "b198" / "obj").glob("*.obj"))
    if not objects:
        sys.exit("names.py: no objects in build/exact/b198/obj: run tools/exact/exact.py b198 first")
    # tools/exact names each object after its source path, and a static after the source's file name
    units = {
        u["path"].replace("/", "_") + ".obj": u.get("unit", os.path.basename(u["path"]))
        for u in json.loads((ROOT / cfg["units"]).read_text())
    }
    for path in objects:
        o = Object(str(path))
        unit = units.get(path.name, path.name)
        for sym in o.symbols.values():
            if sym.name.startswith((".", "@", "$")) or "$" in sym.name:
                continue
            name = c_name(sym.name)
            key = f"{unit}/{name}" if sym.cls == 3 else name
            addr = symbols.get(key, symbols.get(name))
            if addr is None:
                addr = res.original_address(name, {})
            if addr is not None:
                found[addr].add((sym.name, sym.cls == 3, sym.defined))
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true", help="rewrite config/PS2_3_0_1b198/symbols.txt")
    a = ap.parse_args()
    found = compiled_names()
    lines = SYMBOLS.read_text().splitlines()
    parsed = [LINE.match(line) for line in lines]
    chosen, ambiguous = {}, []
    for m in filter(None, parsed):
        name, addr = m[1], int(m[3], 16)
        names = found.get(addr, set())
        # the name an object defines the symbol by wins over the names others reach it by
        defined = {(n, static) for n, static, d in names if d}
        names = defined or {(n, static) for n, static, _ in names}
        if len(names) == 1:
            chosen[addr] = next(iter(names))
        elif names:
            ambiguous.append(f"0x{addr:08X} {name}: {', '.join(sorted(n for n, _ in names))}")
    final = {int(m[3], 16): chosen.get(int(m[3], 16), (m[1], False))[0] for m in parsed if m}
    counts = collections.Counter(final.values())
    for addr, new in final.items():
        if counts[new] > 1 and addr in chosen:
            ambiguous.append(f"0x{addr:08X}: {new} would name {counts[new]} symbols")
            del chosen[addr]
    renamed, out = 0, []
    for line, m in zip(lines, parsed):
        if not m or int(m[3], 16) not in chosen:
            out.append(line)
            continue
        name, section, addr, rest = m[1], m[2], int(m[3], 16), m[4]
        new, static = chosen[addr]
        if new != name:
            renamed += 1
            if static and "scope:local" not in rest:
                rest += " scope:local"
            if not a.write:
                print(f"0x{addr:08X} {name} -> {new}")
        out.append(f"{new} = {section}:0x{addr:08X};{rest}")
    out, sized, added = extents(out, found)
    out, placed = unplaced(out, found)
    for note in ambiguous:
        print("kept:", note, file=sys.stderr)
    print(
        f"{renamed} renamed, {len(ambiguous)} kept as they were, {sized} sizes set, {added} functions added, "
        f"{placed} names placed",
        file=sys.stderr,
    )
    if a.write:
        SYMBOLS.write_text("\n".join(out) + "\n")


def unplaced(lines, found):
    """LINES with a line for each data address the objects reach by one name that symbols.txt has no line for at
    all: a global another unit defines, which a unit linked from its compiled object can then find in the link. An
    address that already has a line keeps it, and a name already used for another address is not added."""
    original = b198.original()
    have = {int(m[3], 16) for m in map(LINE.match, lines) if m}
    used = {m[1] for m in map(LINE.match, lines) if m}
    out, placed = list(lines), 0
    for addr in sorted(set(found) - have):
        names = {(n, static) for n, static, _ in found[addr]}
        if len(names) != 1:
            continue
        ((name, static),) = names
        if name in used or "@" in name:  # a Windows import's decorated name: the link's import libraries have it
            continue
        try:
            section = original.section_for_address(addr)
        except ValueError:
            continue
        # data only: an import's slot is the link's, and a function start symbols.txt lacks is a question for
        # extents() and the split, not a name to add here
        if section.code or section.name == ".idata":
            continue
        kind = "object"
        scope = " scope:local" if static else ""
        below = [(int(m[3], 16), i) for i, line in enumerate(out) if (m := LINE.match(line)) and int(m[3], 16) < addr]
        at = max(below)[1] + 1 if below else len(out)
        out.insert(at, f"{name} = {section.name}:0x{addr:08X}; // type:{kind}{scope}")
        used.add(name)
        placed += 1
    return out, placed


def extents(lines, found):
    """LINES with each function tools/exact found exact given its compiled length (build/exact/b198/match.csv), and a
    line for each such function symbols.txt has no start for: code that compiles to the original's bytes is exactly as
    long as the original's function. No function, exact or not, runs into the next named one. And: tools/exact takes a function's body up to the next symbol of its
    section, so a body can hold a function after it that has no symbol; a length stops at the next named function. And
    a start the splitter guessed (fn_XXXXXXXX) inside an exact function is not a function: it goes."""
    exact = {}
    with open(ROOT / "build" / "exact" / "b198" / "match.csv", newline="") as f:
        for row in csv.DictReader(f):
            if row["status"] == "match":
                exact[int(row["address"], 16)] = int(row["size"])
    guessed = re.compile(r"_?fn_[0-9A-Fa-f]{8}$")
    # the functions tools/exact found exact that symbols.txt has no start for
    have = {int(m[3], 16) for m in map(LINE.match, lines) if m}
    out, added = list(lines), 0
    for addr in sorted(set(exact) - have):
        names = {(n, static) for n, static, d in found.get(addr, ()) if d}
        if len(names) != 1:
            continue
        ((name, static),) = names
        scope = " scope:local" if static else ""
        # after the symbol just below it, so it lands among its unit's
        below = [(int(m[3], 16), i) for i, line in enumerate(out) if (m := LINE.match(line)) and int(m[3], 16) < addr]
        at = max(below)[1] + 1 if below else len(out)
        out.insert(at, f"{name} = .text:0x{addr:08X}; // type:function size:0x{exact[addr]:X}{scope}")
        added += 1
    parsed = sorted(
        ((int(m[3], 16), i, m) for i, line in enumerate(out) if (m := LINE.match(line)) and m[2] == ".text"),
        key=lambda x: (x[0], x[1]),
    )
    named = [a for a, _, m in parsed if not guessed.match(m[1])]
    dropped, sized = set(), 0
    for addr, i, m in parsed:
        if "type:function" not in m[4]:
            continue
        given = re.search(r"size:0x([0-9A-Fa-f]+)", m[4])
        size = exact.get(addr, int(given[1], 16) if given else None)
        if size is None:
            continue
        later = [a for a in named if a > addr]
        size = min(size, later[0] - addr) if later else size  # no function runs into the next named one
        for b, j, n in parsed:
            if addr < b < addr + size and guessed.match(n[1]):
                dropped.add(j)
        text = f"size:0x{size:X}"
        rest = re.sub(r"size:0x[0-9A-Fa-f]+", text, m[4]) if "size:" in m[4] else f"{m[4]} {text}"
        sized += rest != m[4]
        out[i] = f"{m[1]} = {m[2]}:0x{addr:08X};{rest}"
    return [line for i, line in enumerate(out) if i not in dropped], sized, added


if __name__ == "__main__":
    main()
