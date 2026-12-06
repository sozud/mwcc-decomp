#!/usr/bin/env python3
"""Diff one 2.3.3 function against ours, or rank every placed function by how far it is.

    fn.py NAME|0xADDR [--orig] [-n CONTEXT]
    fn.py --status [--unit SUBSTR] [--top N]

Ours is read from build/exact/b233/obj (run `tools/exact/exact.py b233` after editing a unit) and
relocated into 2.3.3's address space with the names exact.py uses (re/derive.py's load); an
operand that is an address prints as the name 2.3.3's map has there, so the diff shows code, not
placement. A target no name source places prints as ?N.

--status compares every placed function's instructions with the original's (functions.csv gives
the original's extent) and writes build/b233-status.csv (unit,name,address,size,status,ndiff):
`same` when the instruction streams are equal (a byte match, or only a relocation differs),
else the number of differing lines; it prints per unit the differing functions with the fewest
changed lines first.
"""

import argparse
import bisect
import collections
import csv
import difflib
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import capstone  # noqa: E402
import derive  # noqa: E402
from coff import REL_DIR32  # noqa: E402
from match import c_name, functions_of  # noqa: E402

UNKNOWN = 0xEE0000


class Map:
    def __init__(self):
        self.cfg, self.objects, self.pe, functions, self.res, self.syms = derive.load()
        self.by_addr = {}
        for k, v in sorted(self.syms.items(), key=lambda kv: (kv[0].startswith(("func_", "data_")), kv[0])):
            self.by_addr.setdefault(v, k.split("/")[-1])
        self.fstart = [a for a, _, _ in functions]
        self.fsize = [n for _, n, _ in functions]
        self._keys = sorted(self.by_addr)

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
        if i >= 0 and v - self._keys[i] < 0x400 and not (0x401000 <= v < 0x4FE000):
            return f"{self.by_addr[self._keys[i]]}+{v - self._keys[i]:#x}"
        return None

    def target(self, o, unit, t):
        name = c_name(t.name)
        own = t.cls == 3 or t.defined
        v = self.syms.get(f"{unit}/{name}") if own else None
        return v if v is not None else self.res.original_address(name, self.syms, unit if own else None)


def lines(code, addr, namer):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out = []

    def sub(m):
        v = int(m.group(0), 16)
        if addr <= v < addr + len(code):
            return f".+{v - addr:#x}"
        n = namer(v)
        return n if n else m.group(0)

    for ins in md.disasm(code, addr):
        out.append(f"{ins.mnemonic} {re.sub(r'0x[0-9a-f]{5,8}', sub, ins.op_str)}".strip())
    while out and out[-1] in ("nop", "int3"):
        out.pop()
    return out


def trim(code, n):
    """The original's bytes up to our length n when only padding follows."""
    return code[:n] if len(code) > n and not code[n:].strip(b"\0\x90\xcc") else code


def relocate(m, o, unit, sec, start, end, addr, orig=b""):
    """Our function's bytes relocated to addr (unknown targets: UNKNOWN + n; a slot for an
    anonymous section's item, a literal or a table, takes orig's bytes there)."""
    sc = o.section(sec)
    data = bytearray(sc.data[start:end].rstrip(b"\x90"))
    unknown = []
    for off, si, typ in sc.relocs:
        if not start <= off < start + len(data):
            continue
        t = o.symbols[si]
        tgt = None
        if t.defined and o.section(t.section) is sc:
            tgt = addr + t.value - start
        elif not derive.is_anon(o, t):
            tgt = m.target(o, unit, t)
        o_ = off - start
        addend = struct.unpack_from("<i", data, o_)[0]
        if tgt is None:
            if typ != REL_DIR32 or not derive.is_anon(o, t):
                unknown.append(c_name(t.name))
                tgt = UNKNOWN + len(unknown) - 1
            elif o_ + 4 <= len(orig):
                data[o_ : o_ + 4] = orig[o_ : o_ + 4]
                continue
            else:
                tgt = 0
        v = tgt + addend if typ == REL_DIR32 else tgt + addend - (addr + o_ + 4)
        struct.pack_into("<I", data, o_, v & 0xFFFFFFFF)
    return bytes(data), unknown


def placed(m):
    """(o, unit, sym, sec, start, end, key, addr or None) for every function of ours."""
    for o, unit in m.objects:
        for s, sec, start, end in functions_of(o):
            name = c_name(s.name)
            key = f"{unit}/{name}" if s.cls == 3 else name
            addr = m.syms.get(key, m.syms.get(name))
            if addr is None:
                addr = m.res.original_address(name, {})
            yield o, unit, s, sec, start, end, key, addr


def status(m, a):
    rows = []
    for o, unit, s, sec, start, end, key, addr in placed(m):
        if a.unit and a.unit not in o.path:
            continue
        if addr is None:
            rows.append((unit, key, "", end - start, "unplaced", ""))
            continue
        st, size = m.extent(addr)
        code = m.pe.read(st, size)
        theirs = lines(code, st, m.name)
        data, _ = relocate(m, o, unit, sec, start, end, st, code)
        theirs = lines(trim(code, len(data)), st, m.name)
        mine = lines(data, st, m.name)
        if mine == theirs:
            rows.append((unit, key, f"{st:08x}", len(data), "same", 0))
            continue
        n = sum(
            1
            for d in difflib.unified_diff(theirs, mine, n=0, lineterm="")
            if d[:1] in "+-" and d[:3] not in ("+++", "---")
        )
        rows.append((unit, key, f"{st:08x}", len(data), "differs", n))
    out = os.path.join(derive.REPO, "build", "b233-status.csv")
    with open(out, "w", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["unit", "name", "address", "size", "status", "ndiff"])
        w.writerows(rows)
    by = collections.defaultdict(list)
    for r in rows:
        by[r[0]].append(r)
    for unit, rs in sorted(by.items()):
        c = collections.Counter(r[4] for r in rs)
        d = sorted((r for r in rs if r[4] == "differs"), key=lambda r: r[5])
        print(f"{unit}: {c['same']} same, {c['differs']} differ, {c['unplaced']} unplaced")
        for r in d[: a.top]:
            print(f"    {r[5]:4d}  {r[1]} @{r[2]} ({r[3]})")
    c = collections.Counter(r[4] for r in rows)
    print(f"total: {dict(c)}; {out}")


def show(m, a):
    if a.name.startswith("0x"):
        addr = int(a.name, 16)
        name = m.name(addr) or a.name
    else:
        name = a.name
        addr = m.syms.get(name)
        if addr is None:
            cands = [k for k in m.syms if k.split("/")[-1] == name]
            if len(cands) == 1:
                name, addr = cands[0], m.syms[cands[0]]
        if addr is None:
            sys.exit(f"{name}: no 2.3.3 address")
    start, size = m.extent(addr)
    code = m.pe.read(start, size)
    theirs = lines(code, start, m.name)
    print(f"{name} @ {start:#x} size {size}")
    if a.orig:
        print("\n".join(theirs))
        return
    want = name.split("/")[-1]
    for o, unit, s, sec, st, end, key, _ in placed(m):
        if c_name(s.name) == want and (key == name or "/" not in name):
            data, unknown = relocate(m, o, unit, sec, st, end, start, code)
            theirs = lines(trim(code, len(data)), start, m.name)
            mine = lines(data, start, m.name)
            print(
                f"ours: {os.path.basename(o.path)} ({len(data)} bytes)"
                + (f"; unknown: {', '.join(f'?{i}={n}' for i, n in enumerate(unknown))}" if unknown else "")
            )
            if mine == theirs:
                print("identical")
            for ln in difflib.unified_diff(theirs, mine, "2.3.3", "ours", n=a.n, lineterm=""):
                print(ln)
            return
    print("(no function of ours by that name)")
    print("\n".join(theirs))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name", nargs="?")
    ap.add_argument("--orig", action="store_true")
    ap.add_argument("-n", type=int, default=3, help="diff context")
    ap.add_argument("--status", action="store_true")
    ap.add_argument("--unit")
    ap.add_argument("--top", type=int, default=8)
    a = ap.parse_args()
    m = Map()
    if a.status:
        status(m, a)
    elif a.name:
        show(m, a)
    else:
        ap.error("NAME or --status")


if __name__ == "__main__":
    main()
