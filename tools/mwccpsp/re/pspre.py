#!/usr/bin/env python3
"""How far each function of ours is from mwccpsp b219's, and which differ only in assert lines.

    pspre.py status [--unit SUBSTR]        build/exact/mwccpsp/status.csv + per-unit summary
    pspre.py fn NAME|0xADDR [-n 3]         our function against the original's, as a diff
    pspre.py asserts [--max-ndiff 12]      functions whose only differences are assert lines

Reads the objects exact.py compiled (build/exact/mwccpsp/obj: run `exact.py mwccpsp` first, or
`--unit` it after editing a unit) and places names as exact.py does (psp_names.py over
config/PSP_3_0_1/symbols.manual.txt). Operands that are addresses are written as names where the
map knows them, so a diff shows code differences, not placement. Needs capstone (.venv).
"""

import argparse
import bisect
import collections
import csv
import difflib
import json
import os
import pickle
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
import exact  # noqa: E402
from coff import REL_DIR32, Object  # noqa: E402
from match import Resolver, c_name, functions_of  # noqa: E402
from pe import PE  # noqa: E402

CFG = exact.COMPILERS["mwccpsp"]
OUT = os.path.join(REPO, "build", "exact", "mwccpsp")
OBJ = os.path.join(OUT, "obj")
UNKNOWN = 0xEE0000


class Psp:
    def __init__(self):
        units = json.load(open(os.path.join(REPO, CFG["units"])))
        self.unit_path = {}
        objects = []
        for u in sorted(units, key=lambda u: u["path"].replace("/", "_")):
            f = os.path.join(OBJ, u["path"].replace("/", "_") + ".obj")
            if os.path.isfile(f):
                un = u.get("unit", os.path.basename(u["path"]))
                objects.append((Object(f), un))
                self.unit_path[un] = u["path"]
        self.objects = objects
        self.pe = PE(os.path.join(REPO, CFG["exe"]))
        rows = list(csv.DictReader(open(os.path.join(REPO, CFG["functions"]))))
        self.fstart = [int(r["start"], 16) for r in rows]
        self.fsize = [int(r["size"]) for r in rows]
        self.syms = self._names(rows)
        self.by_addr = {}
        for k, v in sorted(self.syms.items(), key=lambda kv: (kv[0].startswith(("func_", "data_")), kv[0])):
            self.by_addr.setdefault(v, k.split("/")[-1])
        self._keys = sorted(self.by_addr)

    def _names(self, rows):
        cache = os.path.join(OUT, "names.pickle")
        stamp = max(os.path.getmtime(o.path) for o, _ in self.objects)
        stamp = max(stamp, os.path.getmtime(os.path.join(REPO, "config/PSP_3_0_1/symbols.manual.txt")))
        if os.path.exists(cache) and os.path.getmtime(cache) >= stamp:
            return pickle.load(open(cache, "rb"))
        functions = [(int(r["start"], 16), int(r["size"]), r["unit"]) for r in rows]
        syms = exact.names("mwccpsp", CFG, self.objects, self.pe, functions, Resolver())
        pickle.dump(syms, open(cache, "wb"))
        return syms

    def extent(self, a):
        i = bisect.bisect_right(self.fstart, a) - 1
        if i >= 0 and self.fstart[i] == a:
            return a, self.fsize[i]
        return a, (self.fstart[i + 1] - a if i + 1 < len(self.fstart) else 0x100)

    def name(self, v):
        if v in self.by_addr:
            return self.by_addr[v]
        if UNKNOWN <= v < UNKNOWN + 0x100:
            return f"?{v - UNKNOWN}"
        i = bisect.bisect_right(self._keys, v) - 1
        if i >= 0 and v - self._keys[i] < 0x400 and not (0x401000 <= v < 0x5A0000):
            return f"{self.by_addr[self._keys[i]]}+{v - self._keys[i]:#x}"
        return None

    def address(self, sym, unit):
        name = c_name(sym.name)
        key = f"{unit}/{name}" if sym.cls == 3 else name
        a = self.syms.get(key, self.syms.get(name))
        if a is None:
            m = re.search(r"_([0-9A-Fa-f]{8})$", name)
            a = int(m.group(1), 16) if m else None
        return key, a

    def relocate(self, o, sec, start, end, unit, addr):
        sc = o.section(sec)
        data = bytearray(sc.data[start:end])
        unknown = []
        for off, si, typ in sc.relocs:
            if not start <= off < end:
                continue
            t = o.symbols[si]
            tn = c_name(t.name)
            tgt = self.syms.get(f"{unit}/{tn}") if t.cls == 3 else None
            if tgt is None:
                tgt = self.syms.get(tn)
            if tgt is None:
                m = re.search(r"_([0-9A-Fa-f]{8})$", tn)
                tgt = int(m.group(1), 16) if m else None
            if tgt is None and t.defined and o.section(t.section) is sc:
                tgt = addr + t.value - start
            o_ = off - start
            if o_ + 4 > len(data):
                continue
            addend = struct.unpack_from("<i", data, o_)[0]
            if tgt is None:
                unknown.append(tn)
                orig = self.pe.read(addr + o_, 4)
                if orig and len(orig) == 4:
                    # an unnamed target (a string, a jump table): take the original's slot
                    data[o_ : o_ + 4] = orig
                    continue
                tgt = UNKNOWN + len(unknown) - 1
            v = tgt + addend if typ == REL_DIR32 else tgt + addend - (addr + o_ + 4)
            struct.pack_into("<I", data, o_, v & 0xFFFFFFFF)
        return bytes(data), unknown

    def lines(self, code, addr):
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        out = []

        def sub(m):
            v = int(m.group(0), 16)
            if addr <= v < addr + len(code):
                return f".+{v - addr:#x}"
            n = self.name(v)
            return n if n else m.group(0)

        for ins in md.disasm(code, addr):
            op = re.sub(r"0x[0-9a-f]{5,8}", sub, ins.op_str)
            out.append(f"{ins.mnemonic} {op}".strip())
        while out and out[-1] in ("nop", "int3"):
            out.pop()
        return out

    def each(self, unit_filter=None):
        """(unit, key, addr or None, theirs lines, mine lines, our size)"""
        for o, unit in self.objects:
            if unit_filter and unit_filter not in self.unit_path[unit]:
                continue
            for sym, sec, start, end in functions_of(o):
                key, addr = self.address(sym, unit)
                if addr is None:
                    yield unit, key, None, None, None, end - start
                    continue
                st, size = self.extent(addr)
                theirs = self.lines(self.pe.read(st, size), st)
                data, _ = self.relocate(o, sec, start, end, unit, st)
                yield unit, key, st, theirs, self.lines(data, st), end - start

    def find(self, name):
        for o, unit in self.objects:
            for sym, sec, start, end in functions_of(o):
                key, addr = self.address(sym, unit)
                if name in (key, c_name(sym.name)) or (addr is not None and name == f"{addr:#x}"):
                    return o, unit, key, sec, start, end, addr
        return None


def ndiff(a, b):
    return sum(1 for l in difflib.unified_diff(a, b, n=0, lineterm="") if l[:1] in "+-" and l[:3] not in ("+++", "---"))


def cmd_status(p, a):
    rows = []
    for unit, key, addr, theirs, mine, size in p.each(a.unit):
        path = p.unit_path[unit]
        if addr is None:
            rows.append((path, key, "", size, "unplaced", ""))
        elif theirs == mine:
            rows.append((path, key, f"{addr:08x}", size, "same", 0))
        else:
            rows.append((path, key, f"{addr:08x}", size, "differs", ndiff(theirs, mine)))
    out = os.path.join(OUT, "status.csv")
    with open(out, "w", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["unit", "name", "address", "size", "status", "ndiff"])
        w.writerows(rows)
    by = collections.defaultdict(list)
    for r in rows:
        by[r[0]].append(r)
    for u in sorted(by):
        c = collections.Counter(r[4] for r in by[u])
        diff = sorted((r for r in by[u] if r[4] == "differs"), key=lambda r: r[5])
        print(
            f"{u}: same {c['same']}, differs {c['differs']}, unplaced {c['unplaced']}"
            + ("  | " + ", ".join(f"{r[1]}({r[5]})" for r in diff[: a.top]) if diff else "")
        )
    print(f"total: {dict(collections.Counter(r[4] for r in rows))} -> {out}")


def cmd_fn(p, a):
    if a.name.startswith("0x"):
        addr = int(a.name, 16)
        hit = p.find(a.name) or p.find(p.name(addr) or "")
    else:
        hit = p.find(a.name)
        addr = hit[6] if hit else p.syms.get(a.name)
    if addr is None:
        sys.exit(f"{a.name}: no address")
    st, size = p.extent(addr)
    theirs = p.lines(p.pe.read(st, size), st)
    print(f"{a.name} @ {st:#x} size {size}")
    if not hit or a.orig:
        print("\n".join(theirs))
        return
    o, unit, key, sec, start, end, _ = hit
    data, unknown = p.relocate(o, sec, start, end, unit, st)
    mine = p.lines(data, st)
    print(
        f"ours: {p.unit_path[unit]} {key} ({end - start} bytes)"
        + (f"; unknown targets: {', '.join(f'?{i}={n}' for i, n in enumerate(unknown))}" if unknown else "")
    )
    if theirs == mine:
        print("identical")
    for l in difflib.unified_diff(theirs, mine, "orig", "ours", n=a.n, lineterm=""):
        print(l)


PUSH = re.compile(r"^push (0x[0-9a-f]+|\d+)$")


def assert_shifts(theirs, mine):
    """[shift per differing assert] if the only differences are assert lines, else None."""
    if len(mine) != len(theirs):
        return None
    shifts = []
    for k, (x, y) in enumerate(zip(theirs, mine)):
        if x == y:
            continue
        mx, my = PUSH.match(x), PUSH.match(y)
        # an assert line: push line; push file; call CError_Internal (or the internal error
        # message CError_Internal builds inline: the line, the file, then snprintf)
        near = mine[k + 1 : k + 12]
        if mx and my and ("call CError_Internal" in near or "call snprintf" in near):
            shifts.append(int(mx.group(1), 0) - int(my.group(1), 0))
        else:
            return None
    return shifts or None


def cmd_asserts(p, a):
    found = 0
    for unit, key, addr, theirs, mine, size in p.each(a.unit):
        if addr is None or theirs == mine:
            continue
        s = assert_shifts(theirs, mine)
        if s:
            found += 1
            print(f"{p.unit_path[unit]} {key.split('/')[-1]} shifts {sorted(set(s))} size {size}")
    print(f"{found} functions differ only in assert lines")


def cmd_discover(p, a):
    """Unplaced functions of ours whose bytes (relocation slots masked) occur at exactly one
    unnamed function start of the original's function table."""
    from match import pattern

    named = set(p.syms.values())
    starts = [(st, sz) for st, sz in zip(p.fstart, p.fsize) if st not in named]
    _, tva, tvs, traw, _ = p.pe.section(".text")
    text = bytes(p.pe.data[traw : traw + tvs])
    lo = p.pe.base + tva
    found = collections.defaultdict(list)
    for o, unit in p.objects:
        for sym, sec, start, end in functions_of(o):
            key, addr = p.address(sym, unit)
            if addr is not None:
                continue
            s = o.section(sec)
            body = s.data[start:end].rstrip(b"\x90")
            if len(body) < a.min:
                continue
            relocs = [off - start for off, _, _ in s.relocs if start <= off < start + len(body)]
            rx = pattern(body, {r + k for r in relocs for k in range(4)})
            hits = [
                st
                for st, sz in starts
                if len(body) <= sz <= len(body) + 15 and rx.fullmatch(text[st - lo : st - lo + len(body)])
            ]
            if len(hits) == 1:
                found[hits[0]].append((key, p.unit_path[unit], len(body)))
            elif hits and a.verbose:
                print(f"// {key}: {len(hits)} hits", file=sys.stderr)
    n = 0
    for addr, cands in sorted(found.items()):
        if len(cands) == 1:
            key, path, size = cands[0]
            print(f"{key} = 0x{addr:08X}; // {path} {size}")
            n += 1
        else:
            print(f"// 0x{addr:08X}: {len(cands)} candidates {[c[0] for c in cands]}", file=sys.stderr)
    print(f"// {n} placed", file=sys.stderr)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("status")
    s.add_argument("--unit")
    s.add_argument("--top", type=int, default=8)
    f = sub.add_parser("fn")
    f.add_argument("name")
    f.add_argument("--orig", action="store_true")
    f.add_argument("-n", type=int, default=3)
    x = sub.add_parser("asserts")
    x.add_argument("--unit")
    d = sub.add_parser("discover")
    d.add_argument("--min", type=int, default=1)
    d.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    p = Psp()
    {"status": cmd_status, "fn": cmd_fn, "asserts": cmd_asserts, "discover": cmd_discover}[a.cmd](p, a)


if __name__ == "__main__":
    main()
