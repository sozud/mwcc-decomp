#!/usr/bin/env python3
"""Make a copy of the original b95 that records its operand residue without disturbing it.

    recorder.py OUT_DIR

func_004C3C60 (0x4CDDA0) reads the residue as a memory operand's class/flags (0x4CDDBF, the dword
at [esp]) or an immediate's (0x4CDDF4, [esp+0x18]). A hook that calls printf there writes the
stack below and changes the residue later calls see, so this copy only stores: at each point a
few movs (no push, no call, flags untouched) append the dword, its low byte replaced by the kind
(4 or 3), to a buffer in .reloc (made writable: the exe loads at its preferred base, so its
relocations are never applied). After the compile (0x421201 in MWC_main, past C_Compiler) the
buffer is printed with b95's printf as `@R<hex>` lines. The code lives in CSOM_GenerateSCIObject
(0x4ED520), SOM support no C compile reaches.
"""

import os
import shutil
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "mwccpsp"))
import capstone  # noqa: E402
from pe import PE  # noqa: E402

PRINTF = 0x406870
CAVE = 0x4ED520
CAVE_END = CAVE + 0x600
SCRATCH = 0x626600  # .bss past its last object (0x6265D4), before the page end
COUNT = 0x628000  # .reloc
BUF = 0x628004
# func_004C3C60's memory (4) and immediate (3) operands; func_004C3D50 (0x4CDEC0, kind 5) and
# func_004C3D90 (0x4CDF20, kind 6) write an immediate's kind byte alone and copy the dword
POINTS = [(0x4CDDBF, 0x00, 4), (0x4CDDF4, 0x18, 3), (0x4CDEE3, 0x00, 5), (0x4CDF3C, 0x00, 6)]
DUMP = 0x421201


def moved_at(pe, va):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    out, n = b"", 0
    for ins in md.disasm(pe.read(va, 32), va):
        if ins.mnemonic.startswith("j") or ins.mnemonic in ("call", "ret"):
            sys.exit(f"0x{va:x}: a branch among the moved instructions")
        out += bytes(ins.bytes)
        n += ins.size
        if n >= 5:
            return out
    sys.exit(f"0x{va:x}: no instructions")


def main():
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    src = os.path.join(REPO, "orig", "PS2_3_0_1_b95")
    for f in ("mwccps2.exe", "LMGR326B.DLL"):
        shutil.copy(os.path.join(src, f), out_dir)
    pe = PE(os.path.join(src, "mwccps2.exe"))
    data = bytearray(open(os.path.join(out_dir, "mwccps2.exe"), "rb").read())

    def off(va):
        for name, v, vs, raw, rs in pe.sections:
            if pe.base + v <= va < pe.base + v + vs:
                return raw + va - pe.base - v
        sys.exit(f"0x{va:x}: not in the exe")

    cave = bytearray()

    def at():
        return CAVE + len(cave)

    for va, sp, kind in POINTS:
        moved = moved_at(pe, va)
        start = at()
        cave.extend(b"\xa3" + struct.pack("<I", SCRATCH))  # mov [scratch], eax
        cave.extend(b"\x89\x15" + struct.pack("<I", SCRATCH + 4))  # mov [scratch+4], edx
        cave.extend(b"\x8b\x94\x24" + struct.pack("<I", sp))  # mov edx, [esp+sp]
        cave.extend(b"\xb2" + bytes([kind]))  # mov dl, kind
        cave.extend(b"\xa1" + struct.pack("<I", COUNT))  # mov eax, [count]
        cave.extend(b"\x89\x14\x85" + struct.pack("<I", BUF))  # mov [eax*4+buf], edx
        cave.extend(b"\x8d\x40\x01")  # lea eax, [eax+1]
        cave.extend(b"\xa3" + struct.pack("<I", COUNT))  # mov [count], eax
        cave.extend(b"\x8b\x15" + struct.pack("<I", SCRATCH + 4))  # mov edx, [scratch+4]
        cave.extend(b"\xa1" + struct.pack("<I", SCRATCH))  # mov eax, [scratch]
        cave.extend(moved)
        cave.extend(b"\xe9" + struct.pack("<i", (va + len(moved)) - (at() + 5)))
        data[off(va) : off(va) + len(moved)] = (
            b"\xe9" + struct.pack("<i", start - (va + 5)) + b"\x90" * (len(moved) - 5)
        )

    moved = moved_at(pe, DUMP)
    start = at()
    cave.extend(b"\x60\x9c\x31\xf6")  # pushad; pushfd; xor esi, esi
    loop = at()
    cave.extend(b"\x3b\x35" + struct.pack("<I", COUNT))  # cmp esi, [count]
    jge_at = len(cave)
    cave.extend(b"\x7d\x00")  # jge done
    cave.extend(b"\xff\x34\xb5" + struct.pack("<I", BUF))  # push [esi*4+buf]
    fmt_fix = len(cave) + 1
    cave.extend(b"\x68\0\0\0\0")  # push fmt
    cave.extend(b"\xe8" + struct.pack("<i", PRINTF - (at() + 5)))  # call printf
    cave.extend(b"\x83\xc4\x08\x46")  # add esp, 8; inc esi
    cave.extend(b"\xeb" + struct.pack("<b", loop - (at() + 2)))  # jmp loop
    cave[jge_at + 1] = at() - (CAVE + jge_at + 2)
    cave.extend(b"\x9d\x61")  # popfd; popad
    cave.extend(moved)
    cave.extend(b"\xe9" + struct.pack("<i", (DUMP + len(moved)) - (at() + 5)))
    struct.pack_into("<I", cave, fmt_fix, at())
    cave.extend(b"@R%x\n\0")
    data[off(DUMP) : off(DUMP) + len(moved)] = (
        b"\xe9" + struct.pack("<i", start - (DUMP + 5)) + b"\x90" * (len(moved) - 5)
    )
    if CAVE + len(cave) > CAVE_END:
        sys.exit("the code cave is full")
    data[off(CAVE) : off(CAVE) + len(cave)] = cave
    # the count starts at zero (the dword held .reloc's first block header)
    data[off(COUNT) : off(COUNT) + 4] = b"\0\0\0\0"

    # .reloc writable
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe_off + 6)[0]
    optsize = struct.unpack_from("<H", data, pe_off + 20)[0]
    for i in range(nsec):
        h = pe_off + 24 + optsize + 40 * i
        if data[h : h + 6] == b".reloc":
            struct.pack_into("<I", data, h + 36, struct.unpack_from("<I", data, h + 36)[0] | 0x80000000)
    open(os.path.join(out_dir, "mwccps2.exe"), "wb").write(data)


if __name__ == "__main__":
    main()
