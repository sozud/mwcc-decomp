#!/usr/bin/env python3
"""gen_copts.py: print b137's CompilerLinkerOptions, placed by its compileroptions table.

Reads PSP 3.0.1's struct in include/compiler/CParser.h (its view: no PS2 fields), the pragma of
each field from its comment, and b137's compileroptions table (name, offset, entries of 16 bytes)
from orig/ARM_3_0_b137/mwccarm.exe. A field whose pragma b137 has goes at b137's offset; b137's
own pragmas get fields named after them; the gaps are unknown bytes; PSP fields b137 has no
pragma for come last, not placed.
"""

import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
from pe import PE  # noqa: E402


def table(exe):
    p = PE(exe)
    d = bytes(p.data)
    secs = [(0x400000 + v, rs, ro) for _, v, _, ro, rs in p.sections]

    def off(a):
        for b, rs, ro in secs:
            if b <= a < b + rs:
                return ro + a - b
        return None

    def va(o):
        for b, rs, ro in secs:
            if ro <= o < ro + rs:
                return b + o - ro
        return None

    def cstr(a):
        o = off(a)
        if o is None:
            return None
        s = d[o : d.find(b"\0", o)]
        return s.decode() if 0 < len(s) < 64 and all(32 < c < 127 for c in s) else None

    needle = struct.pack("<I", va(d.find(b"\0cplusplus\0") + 1))
    k = d.find(needle)
    while not all(cstr(struct.unpack_from("<I", d, k + 16 * j)[0]) for j in range(-3, 4)):
        k = d.find(needle, k + 1)
    while cstr(struct.unpack_from("<I", d, k - 16)[0]):
        k -= 16
    out = []
    while (name := cstr(struct.unpack_from("<I", d, k)[0])) is not None:
        v = struct.unpack_from("<I", d, k + 4)[0]
        if v & 0xFFFF != 0xFFFF:
            out.append((name, (v & 0xFFFF) if v & 0xFFFF0000 != 0x40000000 else 0))
        k += 16
    return out


def psp_fields():
    src = open(os.path.join(REPO, "include", "compiler", "CParser.h")).read().split("\n")
    start = next(
        i
        for i, l in enumerate(src)
        if l.startswith("struct CompilerLinkerOptions {") and "mwccpsp 3.0.1 layout" in src[i + 1]
    )
    end = next(i for i in range(start, len(src)) if src[i] == "};")
    body = "\n".join(src[start + 1 : end])
    defs = "#define MWCCPS2 0\n#define COPTS_B210_FIELDS 1\n#define COPTS_B151_FIELDS 1\n#define COPTS_B145_FIELDS 1\n#define COPTS_B119_FIELDS 1\n"
    pp = subprocess.run(["clang-cpp", "-C", "-P", "-w"], input=defs + body, capture_output=True, text=True).stdout
    fields, cur = [], ""
    for line in pp.split("\n"):
        line = line.strip()
        if not line or (not cur and line.startswith("//")):
            continue
        cur = (cur + " " + line).strip()
        if ";" in cur and ("//" in cur or not cur.endswith(";")):
            m = re.match(r"(.*?)\s*(\w+)\s*(\[\s*\w+\s*\])?\s*;\s*//\s*(0x[0-9a-f]+)\s*(.*)", cur)
            if m:
                typ, name, arr, o, comment = m.groups()
                prag = re.findall(r"#pragma (\w+)", comment)
                fields.append(dict(type=typ, name=name, arr=arr or "", psp=int(o, 16), pragmas=prag, comment=comment))
            cur = ""
    for a, b in zip(fields, fields[1:]):
        a["size"] = b["psp"] - a["psp"]
    fields[-1]["size"] = 4
    return fields


def main():
    tab = table(os.path.join(REPO, "orig", "ARM_3_0_b137", "mwccarm.exe"))
    arm = {}
    for name, o in tab:
        arm.setdefault(name, o)
    fields = psp_fields()
    placed, unplaced, used = {}, [], set()
    for f in fields:
        o = next((arm[p] for p in f["pragmas"] if p in arm), None)
        if o is not None and o not in placed:
            placed[o] = f
            used.update(f["pragmas"])
        else:
            unplaced.append(f)
    names = {f["name"] for f in fields}
    for name, o in tab:
        if name in used or o in placed or name in names:
            continue
        placed[o] = dict(type="UInt8", name=name, arr="", size=1, pragmas=[name], comment=f"#pragma {name}", psp=None)
        used.add(name)
    out, pos = [], 0
    for o in sorted(placed):
        f = placed[o]
        if o < pos:
            out.append(f"    // {f['name']} overlaps at 0x{o:03x}")
            unplaced.append(f)
            continue
        if o > pos:
            out.append(f"    UInt8 unk{pos:03X}[{o - pos}]; // 0x{pos:03x}")
        size = (
            f["size"]
            if f["arr"] or f["type"] not in ("UInt8", "char", "Boolean", "SInt8", "signed char", "unsigned char")
            else 1
        )
        decl = f"{f['type']} {f['name']}{f['arr']};"
        out.append(f"    {decl} // 0x{o:03x} {f['comment']}")
        pos = o + size
    out.append(f"    // PSP 3.0.1 fields b137's compileroptions table does not place (0x{pos:03x} on)")
    for f in unplaced:
        out.append(f"    {f['type']} {f['name']}{f['arr']}; // {f['comment']}")
    print("\n".join(out))


if __name__ == "__main__":
    main()
