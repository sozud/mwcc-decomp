#!/usr/bin/env python3
"""Find where our functions are in mwccps2 3.0.1 build 95 by their bytes.

    discover.py [--compilers DIR] [-j N] [--no-compile] [--min 24]

b95 was built with CodeWarrior for Windows 8.3 (mwcc 3.0.3 build 343; the hostscan of the host
compilers finds 1,130 functions of 8.3 builds verbatim in it and 2 of 9.2 builds), so every unit
of config/PS2_3_0_1b95/native/exact_units.json is compiled with that host (cw83/) under wibo,
exactly as tools/exact/exact.py does (build/exact/b95/obj). Then:

1. each function of ours of at least --min bytes whose bytes, relocation slots and assert line
   operands masked and trailing padding cut, occur exactly once in b95's .text is
   placed there (names.found);
2. the relocations of placed functions name further addresses: a DIR32 slot holds target+addend,
   a REL32 slot the displacement to it (names.refs; a name that slots place differently takes the
   address 80% of them agree on, else none; all are listed in conflicts.txt).

Writes tools/mwccps2/b95/re/found.txt and refs.txt (`name = 0xADDR; // how`), and prints counts.
Static names are written Unit.c/name, as the exact tool's resolver reads them.
"""

import argparse
import concurrent.futures as cf
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "exact"))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import exact  # noqa: E402
from coff import REL_DIR32, REL_REL32, Object  # noqa: E402
from match import c_name, functions_of  # noqa: E402
from pe import PE  # noqa: E402

UNITS = os.path.join(REPO, "config", "PS2_3_0_1b95", "native", "exact_units.json")
EXE = os.path.join(REPO, "orig", "PS2_3_0_1_b95", "mwccps2.exe")
OUT = os.path.join(REPO, "build", "exact", "b95")


def text_of(path):
    pe = PE(path)
    data = open(path, "rb").read()
    _, va, vsize, raw, _ = next(s for s in pe.sections if s[0] == ".text")
    return pe, pe.base + va, bytes(data[raw : raw + vsize])


def strip_pad(data, masked):
    end = len(data)
    while end > 0 and data[end - 1] in (0x90, 0x00, 0xCC) and (end - 1) not in masked:
        end -= 1
    return end


def find(text, tstart, data, masked, align=1):
    """Every aligned offset of text where data matches outside masked."""
    # longest unmasked run as the anchor
    best, i = (0, 0), 0
    n = len(data)
    while i < n:
        if i in masked:
            i += 1
            continue
        j = i
        while j < n and j not in masked:
            j += 1
        if j - i > best[1] - best[0]:
            best = (i, j)
        i = j
    a0, a1 = best
    if a1 - a0 < 6:
        return []
    anchor = data[a0:a1]
    hits = []
    p = text.find(anchor)
    while p >= 0:
        s = p - a0
        if s >= 0 and s + n <= len(text):
            seg = text[s : s + n]
            if all(seg[k] == data[k] for k in range(n) if k not in masked):
                hits.append(s)
        p = text.find(anchor, p + 1)
    return hits


def assert_lines(o, sc, start, rel):
    """The line operands of assert calls (`push imm32; push <file>; call CError_Internal`): b95's
    asserts often name other lines than ours (CError_B95_SHIFT), so they do not keep a function
    from being placed."""
    calls = {off for off, si, _ in rel if c_name(o.symbols[si].name) == "CError_Internal"}
    files = {off for off, _, typ in rel if typ == REL_DIR32}
    d = sc.data
    out = set()
    for off in calls:
        p = off - 1 - 5 - 5  # 68 <line>, 68 <file>, e8 <call>
        if (
            p >= 0
            and d[start + p] == 0x68
            and d[start + p + 5] == 0x68
            and p + 6 in files
            and d[start + off - 1] == 0xE8
        ):
            out.update(range(p + 1, p + 5))
    return out


def unit_name(u):
    return u.get("unit", os.path.basename(u["path"]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument(
        "--compilers", default=os.environ.get("MWCC_COMPILERS", os.path.join(REPO, "build", "mwcc-compilers"))
    )
    ap.add_argument("-j", type=int, default=8)
    ap.add_argument("--no-compile", action="store_true")
    ap.add_argument("--min", type=int, default=24)
    ap.add_argument("--units", default=UNITS)
    ap.add_argument("--out", default=OUT)
    a = ap.parse_args()
    units = json.load(open(a.units))
    os.makedirs(os.path.join(a.out, "obj"), exist_ok=True)
    cfg = {"fallback": "-DMWCCPS2=1"}
    built = []
    if a.no_compile:
        for u in units:
            obj = os.path.join(a.out, "obj", u["path"].replace("/", "_") + ".obj")
            if os.path.isfile(obj):
                built.append((u, obj))
    else:
        w = exact.wibo()
        comp = os.path.abspath(a.compilers)
        with cf.ThreadPoolExecutor(a.j) as ex:
            for u, obj, err in ex.map(lambda u: exact.compile_unit(u, cfg, a.out, comp, w), units):
                if obj:
                    built.append((u, obj))
                else:
                    print(f"compile failed: {u['path']}\n{err[-800:]}", file=sys.stderr)
    print(f"{len(built)}/{len(units)} units compiled", flush=True)

    pe, tstart, text = text_of(EXE)
    found = {}  # name -> (addr, how)
    taken = {}
    refs = {}  # name -> {addr: count}
    nfun = nbytes = 0
    for u, obj in built:
        o = Object(obj)
        un = unit_name(u)
        for s, sec, start, end in functions_of(o):
            sc = o.section(sec)
            data = sc.data[start:end]
            masked = set()
            rel = []
            for off, si, typ in sc.relocs:
                if start <= off < end:
                    masked.update(range(off - start, off - start + 4))
                    rel.append((off - start, si, typ))
            masked |= assert_lines(o, sc, start, rel)
            n = strip_pad(data, masked)
            if n < a.min:
                continue
            data = data[:n]
            hits = find(text, tstart, data, masked)
            name = c_name(s.name)
            key = f"{un}/{name}" if s.cls == 3 else name
            if len(hits) != 1:
                continue
            addr = tstart + hits[0]
            if addr in taken and taken[addr] != key:
                continue
            taken[addr] = key
            found[key] = (addr, f"{un} {n}B")
            nfun += 1
            nbytes += n
            seg = text[hits[0] : hits[0] + n]
            for off, si, typ in rel:
                if off + 4 > n:
                    continue
                t = o.symbols[si]
                tn = c_name(t.name)
                if t.name.startswith((".", "$", "@", "??_C")) or (
                    t.defined and t.value == 0 and o.section(t.section).name == t.name
                ):
                    continue
                tkey = f"{un}/{tn}" if t.cls == 3 else tn
                addend = struct.unpack_from("<i", sc.data, start + off)[0]
                if typ == REL_DIR32:
                    ta = (struct.unpack_from("<I", seg, off)[0] - addend) & 0xFFFFFFFF
                elif typ == REL_REL32:
                    ta = (addr + off + 4 + struct.unpack_from("<i", seg, off)[0] - addend) & 0xFFFFFFFF
                else:
                    continue
                refs.setdefault(tkey, {}).setdefault(ta, 0)
                refs[tkey][ta] += 1
    conflicts = []
    ref_out = {}
    for k, d in refs.items():
        best, n = max(d.items(), key=lambda x: x[1])
        if len(d) == 1 or n >= 0.8 * sum(d.values()):
            # a clear majority: the rest are slots whose addend differs (our struct layouts)
            ref_out[k] = best
        if len(d) > 1:
            conflicts.append(f"{k} " + " ".join(f"{x:08X}x{c}" for x, c in sorted(d.items())))
    with open(os.path.join(HERE, "found.txt"), "w") as f:
        f.write("// b95 addresses of our functions found by their bytes (discover.py, host CW 8.3)\n")
        for k, (ad, how) in sorted(found.items(), key=lambda x: x[1][0]):
            f.write(f"{k} = 0x{ad:08X}; // {how}\n")
    with open(os.path.join(HERE, "refs.txt"), "w") as f:
        f.write("// b95 addresses read from the relocation slots of found functions (discover.py)\n")
        for k, ad in sorted(ref_out.items(), key=lambda x: x[1]):
            f.write(f"{k} = 0x{ad:08X};\n")
    with open(os.path.join(HERE, "conflicts.txt"), "w") as f:
        f.write("".join(c + "\n" for c in sorted(conflicts)))
    print(
        f"found {nfun} functions ({nbytes // 1024} KB); {len(ref_out)} names from relocations, {len(conflicts)} conflicts"
    )


if __name__ == "__main__":
    main()
