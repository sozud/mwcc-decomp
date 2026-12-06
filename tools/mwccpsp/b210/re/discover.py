#!/usr/bin/env python3
"""Find where our functions are in mwccpsp 3.0.1 build 210 by their bytes.

    discover.py [--build 210] [--host cw92] [--compilers DIR] [-j N] [--no-compile] [--min 24] [--write]

Every unit of config/PSP_3_0_1/exact_units.json (219's list) is compiled with --host (default
cw92, 219's host) under wibo as tools/exact/exact.py does (build/exact/psp210-<host>/obj), with
-DMWCCPSP_BUILD=210. Each function of ours of at least --min bytes whose bytes (relocation slots
masked, trailing padding cut) occur exactly once in a .text is placed there; this counts the
placements in 210's .text and, for comparison, in 219's. The host that built 210 is the one whose
objects occur verbatim in it.

--write: also writes tools/mwccpsp/b210/re/found.txt (210 addresses of our functions) and
refs.txt (addresses read from the relocation slots of the placed functions, majority vote).

--build N looks in build N (orig/PSP_3_0_1_bN) instead, compiling with -DMWCCPSP_BUILD=N
(build/exact/pspN-<host>/obj).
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
sys.path.insert(0, os.path.join(REPO, "tools", "mwccps2", "b95", "re"))
import exact  # noqa: E402
from coff import REL_DIR32, REL_REL32, Object  # noqa: E402
from discover import find, strip_pad, text_of  # noqa: E402
from match import c_name, functions_of  # noqa: E402

UNITS = os.path.join(REPO, "config", "PSP_3_0_1", "exact_units.json")
EXE219 = os.path.join(REPO, "orig", "PSP_3_0_1", "mwccpsp.exe")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument(
        "--compilers", default=os.environ.get("MWCC_COMPILERS", os.path.join(REPO, "build", "mwcc-compilers"))
    )
    ap.add_argument("--build", type=int, default=210)
    ap.add_argument("--host", default="cw92")
    ap.add_argument("-j", type=int, default=3)
    ap.add_argument("--no-compile", action="store_true")
    ap.add_argument("--min", type=int, default=24)
    ap.add_argument("--units", default=UNITS)
    ap.add_argument("--write", action="store_true")
    a = ap.parse_args()
    units = json.load(open(a.units))
    for u in units:
        u["host"] = a.host
        if "-DMWCCPSP=1" in u["args"]:
            u["args"] = u["args"] + [f"-DMWCCPSP_BUILD={a.build}"]
    out = os.path.join(REPO, "build", "exact", f"psp{a.build}-{a.host}")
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
        with cf.ThreadPoolExecutor(a.j) as ex:
            for u, obj, err in ex.map(lambda u: exact.compile_unit(u, {}, out, comp, w), units):
                if obj:
                    built.append((u, obj))
                else:
                    print(f"compile failed: {u['path']}\n{err[-400:]}", file=sys.stderr)
    print(f"{a.host}: {len(built)}/{len(units)} units compiled", flush=True)

    exe = os.path.join(REPO, "orig", f"PSP_3_0_1_b{a.build}", "mwccpsp.exe")
    texts = {str(a.build): text_of(exe), "219": text_of(EXE219)}
    counts = {k: [0, 0] for k in texts}
    total = 0
    found, taken, refs = {}, {}, {}
    for u, obj in built:
        o = Object(obj)
        un = u.get("unit", os.path.basename(u["path"]))
        for s, sec, start, end in functions_of(o):
            sc = o.section(sec)
            data = sc.data[start:end]
            masked, rel = set(), []
            for off, si, typ in sc.relocs:
                if start <= off < end:
                    masked.update(range(off - start, off - start + 4))
                    rel.append((off - start, si, typ))
            n = strip_pad(data, masked)
            if n < a.min:
                continue
            data = data[:n]
            total += 1
            name = c_name(s.name)
            key = f"{un}/{name}" if s.cls == 3 else name
            for k, (pe, tstart, text) in texts.items():
                hits = find(text, tstart, data, masked)
                if len(hits) != 1:
                    continue
                counts[k][0] += 1
                counts[k][1] += n
                if k != str(a.build):
                    continue
                addr = tstart + hits[0]
                if addr in taken and taken[addr] != key:
                    continue
                taken[addr] = key
                found[key] = (addr, f"{un} {n}B")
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
    for k, (nf, nb) in counts.items():
        print(f"{a.host}: {nf} of {total} functions ({nb // 1024} KB) occur exactly once in b{k}'s .text")
    if a.write:
        d = os.path.join(HERE)
        ref_out = {}
        for k, dd in refs.items():
            best, n = max(dd.items(), key=lambda x: x[1])
            if len(dd) == 1 or n >= 0.8 * sum(dd.values()):
                ref_out[k] = best
        with open(os.path.join(d, "found.txt"), "w") as f:
            f.write(f"// b{a.build} addresses of our functions found by their bytes (discover.py, host {a.host})\n")
            for k, (ad, how) in sorted(found.items(), key=lambda x: x[1][0]):
                f.write(f"{k} = 0x{ad:08X}; // {how}\n")
        with open(os.path.join(d, "refs.txt"), "w") as f:
            f.write(f"// b{a.build} addresses read from the relocation slots of found functions (discover.py)\n")
            for k, ad in sorted(ref_out.items(), key=lambda x: x[1]):
                f.write(f"{k} = 0x{ad:08X};\n")
        print(f"wrote found.txt ({len(found)}), refs.txt ({len(ref_out)})")


if __name__ == "__main__":
    main()
