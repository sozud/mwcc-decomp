#!/usr/bin/env python3
"""Find where our functions are in mwccarm 3.0 build 137 by their bytes.

    discover.py [--compilers DIR] [-j N] [--no-compile] [--min 24] [--sets psp219,ps2b210,arm137]

b137 was built with CodeWarrior for Windows 9.2 (cw92), the host of PS2 b103 and later and of
every PSP build (/srv/mwcc/arm-survey). No unit set of ours is ARM's, so the units are compiled
in up to three configurations, each with cw92 under wibo as tools/exact/exact.py does:

  psp219    config/PSP_3_0_1/exact_units.json as it is (the nearest build by date)
  ps2b210   config/PS2_3_0_1/exact_units.json as it is (MWCCPS2's 128-bit CInt64 and layouts)
  arm137    config/ARM_3_0_b137/exact_units.json (our ARM units, -DMWCCARM=1), when it exists
  msl92     the MSL and runtime units of config/PS2_3_0_1b198/native/exact_units.json
            (CodeWarrior 9.2's library, statically linked into b137 as into PS2 b198)

into build/arm137/re/<set>/obj. Then, earlier sets first:

1. each function of ours of at least --min bytes whose bytes (relocation slots and the line
   operands of assert calls masked, trailing padding cut) occur exactly once in b137's .text is
   placed there (found.txt); an address keeps the first name placed at it;
2. the relocations of placed functions name further addresses: a DIR32 slot holds target+addend,
   a REL32 slot the displacement to it (refs.txt: the address 80% of the slots agree on; every
   disagreement is listed in conflicts.txt).

Writes tools/mwccarm/b137/re/{found,refs,conflicts}.txt (`name = 0xADDR; // how`) and prints
counts per set. Static names are written Unit.c/name, as the exact tool's resolver reads them.
"""

import argparse
import concurrent.futures as cf
import importlib.util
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

# b95 discover.py's byte search (loaded by path: this module has the same name)
_spec = importlib.util.spec_from_file_location(
    "b95_discover", os.path.join(REPO, "tools", "mwccps2", "b95", "re", "discover.py")
)
_b95 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_b95)
assert_lines, find, strip_pad, text_of = _b95.assert_lines, _b95.find, _b95.strip_pad, _b95.text_of

EXE = os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe")
SETS = {
    "psp219": os.path.join(REPO, "config", "PSP_3_0_1", "exact_units.json"),
    "ps2b210": os.path.join(REPO, "config", "PS2_3_0_1", "exact_units.json"),
    "arm137": os.path.join(REPO, "config", "ARM_3_0_b137", "exact_units.json"),
    "msl92": os.path.join(REPO, "config", "PS2_3_0_1b198", "native", "exact_units.json"),
}
LIBRARY = ("src/msl/", "src/runtime/")


def load_units(name):
    """The units of a set (msl92: only the library units of b198's list; the others: none of them)."""
    units = json.load(open(SETS[name]))
    lib = name == "msl92"
    return [u for u in units if u["path"].startswith(LIBRARY) == lib]


def unit_name(u):
    return u.get("unit", os.path.basename(u["path"]))


def build(name, path, a):
    units = load_units(name)
    for u in units:
        u["host"] = "cw92"
    out = os.path.join(REPO, "build", "arm137", "re", name)
    os.makedirs(os.path.join(out, "obj"), exist_ok=True)
    built = []
    if a.no_compile:
        for u in units:
            obj = os.path.join(out, "obj", u["path"].replace("/", "_") + ".obj")
            if os.path.isfile(obj):
                built.append((u, obj))
    else:
        w = exact.wibo()
        comp = os.path.abspath(a.compilers)
        cfg = {"fallback": "-DMWCCPS2=1"}
        with cf.ThreadPoolExecutor(a.j) as ex:
            for u, obj, err in ex.map(lambda u: exact.compile_unit(u, cfg, out, comp, w), units):
                if obj:
                    built.append((u, obj))
                else:
                    print(f"{name}: compile failed: {u['path']}\n{err[-400:]}", file=sys.stderr)
    print(f"{name}: {len(built)}/{len(units)} units compiled", flush=True)
    return built


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument(
        "--compilers", default=os.environ.get("MWCC_COMPILERS", os.path.join(REPO, "build", "mwcc-compilers"))
    )
    ap.add_argument("-j", type=int, default=2)
    ap.add_argument("--no-compile", action="store_true")
    ap.add_argument("--min", type=int, default=24)
    ap.add_argument("--sets", default="arm137,psp219,ps2b210,msl92")
    a = ap.parse_args()

    pe, tstart, text = text_of(EXE)
    found = {}  # name -> (addr, how)
    taken = {}
    refs = {}  # name -> {addr: count}
    for set_name in a.sets.split(","):
        if not os.path.exists(SETS[set_name]):
            print(f"{set_name}: no {os.path.relpath(SETS[set_name], REPO)}, skipped")
            continue
        nfun = nbytes = 0
        for u, obj in build(set_name, SETS[set_name], a):
            o = Object(obj)
            un = unit_name(u)
            for s, sec, start, end in functions_of(o):
                sc = o.section(sec)
                data = sc.data[start:end]
                masked, rel = set(), []
                for off, si, typ in sc.relocs:
                    if start <= off < end:
                        masked.update(range(off - start, off - start + 4))
                        rel.append((off - start, si, typ))
                masked |= assert_lines(o, sc, start, rel)
                n = strip_pad(data, masked)
                if n < a.min:
                    continue
                data = data[:n]
                name = c_name(s.name)
                key = f"{un}/{name}" if s.cls == 3 else name
                hits = find(text, tstart, data, masked)
                if len(hits) != 1:
                    continue
                addr = tstart + hits[0]
                if (addr in taken and taken[addr] != key) or key in found:
                    continue
                taken[addr] = key
                found[key] = (addr, f"{set_name} {un} {n}B")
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
        print(f"{set_name}: {nfun} more functions placed ({nbytes // 1024} KB)", flush=True)

    conflicts, ref_out = [], {}
    for k, d in refs.items():
        best, n = max(d.items(), key=lambda x: x[1])
        if len(d) == 1 or n >= 0.8 * sum(d.values()):
            ref_out[k] = best
        if len(d) > 1:
            conflicts.append(f"{k} " + " ".join(f"{x:08X}x{c}" for x, c in sorted(d.items())))
    with open(os.path.join(HERE, "found.txt"), "w") as f:
        f.write("// b137 addresses of our functions found by their bytes (discover.py, host CW 9.2)\n")
        for k, (ad, how) in sorted(found.items(), key=lambda x: x[1][0]):
            f.write(f"{k} = 0x{ad:08X}; // {how}\n")
    with open(os.path.join(HERE, "refs.txt"), "w") as f:
        f.write("// b137 addresses read from the relocation slots of found functions (discover.py)\n")
        for k, ad in sorted(ref_out.items(), key=lambda x: x[1]):
            f.write(f"{k} = 0x{ad:08X};\n")
    with open(os.path.join(HERE, "conflicts.txt"), "w") as f:
        f.write("".join(c + "\n" for c in sorted(conflicts)))
    nb = sum(int(h.split()[-1][:-1]) for _, h in found.values())
    print(
        f"found {len(found)} functions ({nb // 1024} KB); {len(ref_out)} names from relocations, {len(conflicts)} conflicts"
    )


if __name__ == "__main__":
    main()
