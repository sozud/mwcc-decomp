#!/usr/bin/env python3
"""Write config/PS2_3_0_1b95/native/ (the native build's and the exact tool's view of b95) from
what discover.py found and b119's map.

    gen_config.py

Inputs:
  found.txt, refs.txt      our functions placed in b95 by their bytes, and the names their
                           relocation slots point at (discover.py)
  fuzzy.txt                our functions placed by what they refer to (fuzzy.py)
  tables.txt               names of what the generated tables point at (table_names.py)
  harvest.txt              names read from aligned instructions of placed functions (harvest.py)
  manual.txt               hand-placed names (wins over everything)
  b119's config            config/PS2_3_0_1b119/native/{symbols.txt,addrmap.csv,functions.csv}

Functions: b95's function table is recovered from the exe (functions.py: call targets and code
pointers) plus every found start. b119's functions are paired with b95's: found names are anchors
(a monotonic chain of them); between two anchors, when both builds have the same number of
functions, they pair in order (pairs.csv). Names b119 has at a paired function's start move to
the b95 start.

Data (and anything else that is not a function start): b119 -> b95 by the nearest anchors on both
sides (b119 address of a name with a b95 address), when they agree on the delta and are within
WINDOW bytes; otherwise the name gets no b95 address.

Outputs: symbols.txt (name = b95 address), addrmap.csv (PSP -> b95: b119's PSP -> b119 rows moved
through the b119 -> b95 map, plus the func_/data_ names discover.py placed directly),
functions.csv (start,size,unit of b95's functions), pairs.csv (b119_start,b95_start,how).
"""

import bisect
import csv
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
from match import load_symbols  # noqa: E402

B119 = os.path.join(REPO, "config", "PS2_3_0_1b119", "native")
DST = os.path.join(REPO, "config", "PS2_3_0_1b95", "native")
EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
WINDOW = 0x200
PSPNAME = re.compile(r"^(?:func|data)_([0-9A-Fa-f]{8})$")


def load(path):
    return load_symbols(path) if os.path.exists(path) else {}


class AddrMap:
    """b119's PSP -> b119 map (ps2_map.AddrMap's rule)."""

    def __init__(self, path):
        self.exact = {int(r["psp"], 16): int(r["ps2"], 16) for r in csv.DictReader(open(path))}
        self.keys = sorted(self.exact)

    def __call__(self, a, window=0x400):
        if a in self.exact:
            return self.exact[a]
        i = bisect.bisect_left(self.keys, a)
        lo = self.keys[i - 1] if i > 0 else None
        hi = self.keys[i] if i < len(self.keys) else None
        dl = self.exact[lo] - lo if lo is not None and a - lo <= window else None
        dh = self.exact[hi] - hi if hi is not None and hi - a <= window else None
        if dl is not None and (dh is None or dl == dh):
            return a + dl
        if dh is not None and dl is None:
            return a + dh
        return None


def b95_functions(found_starts):
    out = subprocess.run(
        [sys.executable, os.path.join(HERE, "functions.py"), EXE], capture_output=True, text=True, check=True
    ).stdout
    rows = list(csv.DictReader(out.splitlines()))
    starts = {int(r["start"], 16) for r in rows}
    end = max(int(r["end"], 16) for r in rows)
    units = {int(r["start"], 16): r["unit"] for r in rows}
    starts |= {a for a in found_starts if a < end}
    s = sorted(starts)
    return [(a, (s[i + 1] if i + 1 < len(s) else end) - a, units.get(a, "")) for i, a in enumerate(s)]


def lis(pairs):
    """Longest chain of (x, y) increasing in both."""
    pairs = sorted(pairs)
    tails, prev = [], [None] * len(pairs)
    for i, (_, y) in enumerate(pairs):
        j = bisect.bisect_left([pairs[t][1] for t in tails], y)
        if j > 0:
            prev[i] = tails[j - 1]
        if j == len(tails):
            tails.append(i)
        else:
            tails[j] = i
    out, k = [], tails[-1] if tails else None
    while k is not None:
        out.append(pairs[k])
        k = prev[k]
    return out[::-1]


class Image:
    """An exe's initialised data sections, each relocated dword replaced by a token for what it
    points at (a hash of the C string there, else the target's section), so pointer tables
    align by content."""

    def __init__(self, path):
        import hashlib
        import struct

        sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
        from pe import PE

        pe = PE(path)
        raw = open(path, "rb").read()
        self.secs = {}
        rel = sorted(pe.relocations())
        allsecs = [(n, pe.base + va, vs, off, rs) for n, va, vs, off, rs in pe.sections]

        def read(a, n):
            for _, st, vs, off, rs in allsecs:
                if st <= a < st + vs:
                    o = a - st
                    return raw[off + o : off + min(o + n, rs)]
            return b""

        def token(v):
            for n, st, vs, _, _ in allsecs:
                if st <= v < st + vs:
                    if n in (".rdata", ".data"):
                        txt = read(v, 256).split(b"\0")[0]
                        if len(txt) >= 2 and all(32 <= c < 127 or c in (9, 10, 13) for c in txt):
                            return hashlib.blake2b(txt, digest_size=4).digest()
                    return {".text": b"\xfeT\xfe\x01", ".data": b"\xfeD\xfe\x02", ".rdata": b"\xfeR\xfe\x03"}.get(
                        n, b"\xfeB\xfe\x04"
                    )
            return b"\xfe?\xfe\x05"

        for name, va, vsize, off, rsize in pe.sections:
            if name not in (".rdata", ".data"):
                continue
            start = pe.base + va
            b = bytearray(raw[off : off + min(vsize, rsize)])
            b += bytes(vsize - len(b))
            for r in rel:
                if start <= r < start + vsize - 3:
                    v = struct.unpack_from("<I", b, r - start)[0]
                    b[r - start : r - start + 4] = token(v)
            self.secs[name] = (start, bytes(b))

    def section(self, a):
        for name, (s, b) in self.secs.items():
            if s <= a < s + len(b):
                return name
        return None


def data_map(img119, img95, pts):
    """b119 -> b95 for .rdata/.data bytes: [(b119 start, b95 start, length)]. The sections are
    aligned word by word (difflib over 4-byte words), then the gaps between matched runs byte by
    byte (strings move by other than 4)."""
    import difflib

    out = []
    for name, (s1, b1) in img119.secs.items():
        if name not in img95.secs:
            continue
        s2, b2 = img95.secs[name]
        A = [b1[i : i + 4] for i in range(0, len(b1), 4)]
        B = [b2[i : i + 4] for i in range(0, len(b2), 4)]
        words = [
            (4 * i, 4 * j, 4 * n)
            for i, j, n in difflib.SequenceMatcher(None, A, B, autojunk=False).get_matching_blocks()
            if n
        ]
        prev = (0, 0)
        for x, y, n in words + [(len(b1), len(b2), 0)]:
            ga, gb = b1[prev[0] : x], b2[prev[1] : y]
            if ga and gb and len(ga) <= 0x4000 and len(gb) <= 0x4000:
                for i, j, m in difflib.SequenceMatcher(None, ga, gb, autojunk=False).get_matching_blocks():
                    if m >= 4:
                        out.append((s1 + prev[0] + i, s2 + prev[1] + j, m))
            if n:
                out.append((s1 + x, s2 + y, n))
            prev = (x + n, y + n)
    return sorted(out)


def main():
    sym119 = load(os.path.join(B119, "symbols.txt"))
    amap119 = AddrMap(os.path.join(B119, "addrmap.csv"))
    found = load(os.path.join(HERE, "found.txt"))
    refs = load(os.path.join(HERE, "refs.txt"))
    manual = load(os.path.join(HERE, "manual.txt"))
    fuzzy = load(os.path.join(HERE, "fuzzy.txt"))
    tables = load(os.path.join(HERE, "tables.txt"))
    harvest = load(os.path.join(HERE, "harvest.txt"))

    def b119_of(name):
        if name in sym119:
            return sym119[name]
        m = PSPNAME.match(name.split("/")[-1])
        return amap119(int(m.group(1), 16)) if m else None

    # most trusted first; a name whose b95 address already belongs to a name b119 keeps at
    # another address is refused (two names at one address share storage natively)
    placed, owner, refused = {}, {}, []
    sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
    from pe import PE

    pe = PE(EXE)
    text = next((pe.base + va, pe.base + va + vs) for n, va, vs, off, rs in pe.sections if n == ".text")
    for label, src in (
        ("manual", manual),
        ("found", found),
        ("tables", tables),
        ("refs", refs),
        ("harvest", harvest),
        ("fuzzy", fuzzy),
    ):
        for k, v in src.items():
            if k in placed:
                continue
            b = b119_of(k)
            if label in ("harvest", "fuzzy"):
                # weaker evidence: no sharing unless b119 has both names at one address
                clash = [o for o in owner.get(v, ()) if b is None or b119_of(o) != b]
            else:
                clash = [o for o in owner.get(v, ()) if b is not None and b119_of(o) is not None and b119_of(o) != b]
                if b is None and not text[0] <= v < text[1]:
                    # data: a name b119 lacks (refs.txt's names of the generic back end, which the
                    # native also compiles with other sizes) aliased to a name b119 has would share
                    # the smaller storage natively (scratch_registers is 5 classes, b95's 7)
                    clash += [o for o in owner.get(v, ()) if b119_of(o) is not None]
            if label != "manual" and not text[0] <= v < text[1]:
                # data placed by hand keeps its address to itself (a PSP-named alias of it from
                # the relocations would refuse the hand-placed name below)
                clash += [o for o in owner.get(v, ()) if o in manual and b119_of(o) != b]
            if clash:
                refused.append(f"{label} {k} = 0x{v:08X} (b119 {b if b is None else hex(b)}): taken by {clash[0]}")
                continue
            placed[k] = v
            owner.setdefault(v, []).append(k)
    # the same the other way round, for a name b119 lacks that came first
    for v, names in owner.items():
        if text[0] <= v < text[1] or len(names) < 2:
            continue
        kept = [k for k in names if b119_of(k) is not None]
        if kept:
            for k in names:
                if b119_of(k) is None:
                    del placed[k]
                    refused.append(f"data {k} = 0x{v:08X} (b119 None): shares storage with {kept[0]}")
            owner[v] = kept
    with open(os.path.join(HERE, "refused.txt"), "w") as fh:
        fh.write("".join(r + "\n" for r in refused))
    print(f"{len(refused)} placements refused (refused.txt)")

    f119 = [(int(r["start"], 16), int(r["size"])) for r in csv.DictReader(open(os.path.join(B119, "functions.csv")))]
    f119_starts = [a for a, _ in f119]
    f119_set = set(f119_starts)
    funcs95 = b95_functions(set(found.values()))
    f95_starts = [a for a, _, _ in funcs95]
    f95_set = set(f95_starts)

    # anchors: found functions whose b119 address is a b119 function start
    anchors = set()
    for k, v in found.items():
        b = b119_of(k)
        if b in f119_set and v in f95_set:
            anchors.add((b, v))
    for k, v in list(manual.items()) + list(fuzzy.items()):
        b = b119_of(k)
        if b in f119_set and v in f95_set:
            anchors.add((b, v))
    chain = lis(anchors)
    pair = {b: (v, "found") for b, v in chain}
    # between anchors: equal counts pair in order
    gaps_eq = gaps_ne = 0
    bounds = [(0, 0)] + chain + [(1 << 32, 1 << 32)]
    for (b0, v0), (b1, v1) in zip(bounds, bounds[1:]):
        i0, i1 = bisect.bisect_right(f119_starts, b0), bisect.bisect_left(f119_starts, b1)
        j0, j1 = bisect.bisect_right(f95_starts, v0), bisect.bisect_left(f95_starts, v1)
        if i1 - i0 == 0:
            continue
        if i1 - i0 == j1 - j0:
            gaps_eq += 1
            for b, v in zip(f119_starts[i0:i1], f95_starts[j0:j1]):
                pair[b] = (v, "order")
        else:
            gaps_ne += 1
    print(f"{len(chain)} anchors of {len(anchors)}; {gaps_eq} gaps paired in order, {gaps_ne} not")

    # b119 -> b95 for any address: function starts by the pairing, the rest by agreeing neighbours
    pts = {}
    for k, v in placed.items():
        b = b119_of(k)
        if b is not None:
            pts.setdefault(b, set()).add(v)
    for b, (v, _) in pair.items():
        pts.setdefault(b, set()).add(v)
    pts = {b: next(iter(v)) for b, v in pts.items() if len(v) == 1}
    keys = sorted(pts)
    img119 = Image(os.path.join(REPO, "orig", "PS2_3_0_1_b119", "mwccps2.exe"))
    img95 = Image(EXE)
    blocks = data_map(img119, img95, pts)
    bstarts = [b[0] for b in blocks]
    print(f"data alignment: {len(blocks)} blocks, {sum(b[2] for b in blocks) // 1024} KB")

    # data items by content: each b119 item (from its address to the next address b119's map
    # knows) searched in b95's sections; a unique hit places it
    known119 = sorted(set(sym119.values()) | set(amap119.exact.values()) | set(pts))
    hay = {n: b for n, (_, b) in img95.secs.items()}
    by_content = {}

    def content95(b):
        if b in by_content:
            return by_content[b]
        r = None
        sec = img119.section(b)
        if sec:
            s1, b1 = img119.secs[sec]
            i = bisect.bisect_right(known119, b)
            end = min(known119[i] if i < len(known119) else s1 + len(b1), s1 + len(b1), b + 256)
            item = b1[b - s1 : end - s1]
            if len(item) >= 8 and len(set(item)) > 2:
                hits = []
                for n, h in hay.items():
                    p = h.find(item)
                    while p >= 0 and len(hits) < 2:
                        hits.append(img95.secs[n][0] + p)
                        p = h.find(item, p + 1)
                if len(hits) == 1:
                    r = hits[0]
        by_content[b] = r
        return r

    def to95(b):
        if b in pts:
            return pts[b]
        if b in f119_set:
            return None  # an unpaired function start
        if img119.section(b):
            c = content95(b)
            if c is not None:
                return c
            i = bisect.bisect_right(bstarts, b) - 1
            if i >= 0 and b < blocks[i][0] + blocks[i][2]:
                return blocks[i][1] + (b - blocks[i][0])
            return None
        i = bisect.bisect_left(keys, b)
        lo = keys[i - 1] if i > 0 else None
        hi = keys[i] if i < len(keys) else None
        dl = pts[lo] - lo if lo is not None and b - lo <= WINDOW else None
        dh = pts[hi] - hi if hi is not None and hi - b <= WINDOW else None
        # inside a function, only when the function is paired and the same size in both builds
        fi = bisect.bisect_right(f119_starts, b) - 1
        if 0 <= fi < len(f119) and b < f119[fi][0] + f119[fi][1]:
            fs = f119[fi][0]
            if fs in pair:
                v = pair[fs][0]
                vi = bisect.bisect_left(f95_starts, v)
                if vi < len(funcs95) and funcs95[vi][1] == f119[fi][1]:
                    return v + (b - fs)
            return None
        if dl is not None and dh is not None and dl == dh:
            return b + dl
        return None

    names = dict(placed)
    # b119 address of each placed b95 address: a moved name may share a b95 address only with
    # names b119 also has at its address (aliases)
    claimed = {}
    for k, v in placed.items():
        claimed.setdefault(v, set()).add(b119_of(k))
    moved = clash = 0
    for k, b in sym119.items():
        if k in names:
            continue
        v = to95(b)
        if v is None:
            continue
        if v in claimed and b not in claimed[v]:
            clash += 1
            continue
        names[k] = v
        claimed.setdefault(v, set()).add(b)
        moved += 1
    print(f"{clash} b119 names not moved: their b95 address belongs to another name")
    os.makedirs(DST, exist_ok=True)
    with open(os.path.join(DST, "symbols.txt"), "w") as f:
        f.write("// PS2 3.0.1 b95 addresses of the names the sources use (tools/mwccps2/b95/re/gen_config.py):\n")
        f.write("// found by their bytes, read from relocations, or moved from b119's map\n")
        for k, v in sorted(names.items(), key=lambda x: (x[1], x[0])):
            f.write(f"{k} = 0x{v:08X};\n")
    # PSP -> b95
    rows = {}
    for psp, b in amap119.exact.items():
        v = to95(b)
        if v is not None:
            rows[psp] = (v, "b119")
    # PSP-named functions and data our sources use whose b119 address b119 only knows by
    # interpolating its map: moved through b119 -> b95 like the exact rows
    used = set()
    for top in ("src", "include"):
        for root, _, files in os.walk(os.path.join(REPO, top)):
            if os.sep + "native" + os.sep in root + os.sep:
                continue
            for fn in files:
                if fn.endswith((".c", ".h", ".cpp")):
                    used.update(
                        re.findall(
                            r"\b(?:func|data)_([0-9A-F]{8})\b", open(os.path.join(root, fn), errors="replace").read()
                        )
                    )
    extra = 0
    for h in used:
        psp = int(h, 16)
        if psp in rows:
            continue
        b = amap119(psp)
        v = to95(b) if b is not None else None
        if v is not None:
            rows[psp] = (v, "b119-interpolated")
            extra += 1
    print(f"{extra} PSP->b95 rows for names b119 interpolates")
    for k, v in placed.items():
        m = PSPNAME.match(k.split("/")[-1])
        if m:
            rows[int(m.group(1), 16)] = (v, "direct")
    with open(os.path.join(DST, "addrmap.csv"), "w") as f:
        f.write("psp,ps2,votes,other\n")
        for psp, (v, how) in sorted(rows.items()):
            f.write(f"{psp:08X},{v:08X},1,0\n")
    with open(os.path.join(DST, "functions.csv"), "w") as f:
        f.write("start,size,unit\n")
        for a, n, u in funcs95:
            f.write(f"{a:08x},{n},{u}\n")
    with open(os.path.join(HERE, "pairs.csv"), "w") as f:
        f.write("b119_start,b95_start,how\n")
        for b, (v, how) in sorted(pair.items()):
            f.write(f"{b:08x},{v:08x},{how}\n")
    print(
        f"{len(names)} names ({len(placed)} placed, {moved} moved from b119; b119 has {len(sym119)}); "
        f"{len(rows)} PSP->b95 rows (b119 has {len(amap119.exact)}); {len(pair)} of {len(f119)} b119 functions paired; "
        f"{len(funcs95)} b95 functions"
    )


if __name__ == "__main__":
    main()
