#!/usr/bin/env python3
"""Make a copy of the original 011126 that prints values on entry to chosen functions.

    hook.py [--cave=VA:SIZE] OUT_DIR "VA|FORMAT|ARG,ARG,..." [...]

Each hook replaces the whole instructions at the start of the function at VA (at least 5
bytes) with a jump into a code cave in .text's file padding, which saves the registers, calls
011126.s printf(FORMAT, values...), restores them, runs the moved instructions and jumps back.
An ARG is spOFF (the dword at esp + OFF where the hook is, for a hook inside a function),
ret (the return address), a register (eax .. edi, its value at the hook), memADDR (the dword at address ADDR), argN (the Nth dword
argument), argN+OFF (the dword at argument N + OFF; more +OFF
steps dereference again, a NULL on the way gives 0) or ...+OFF.b / .w (a byte / word, zero-extended). Use %x/%d in FORMAT; "\\n" is a newline.
Example: hook.py build/hooked "0x490fb0|UPD alias=%x type=%d\\n|arg0,arg0+0x2c.b"
A research aid (tools/mwccps2/b95/re): nothing else uses its output.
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

PRINTF = 0x403B70  # 011126 printf
REGS = {"edi": 4, "esi": 8, "ebp": 12, "ebx": 20, "edx": 24, "ecx": 28, "eax": 32}


def main():
    argv = sys.argv[1:]
    cave_arg = None
    if argv and argv[0].startswith("--cave="):
        cave_arg = argv.pop(0)[len("--cave=") :]
    out = argv[0]
    os.makedirs(out, exist_ok=True)
    src = os.path.join(REPO, "orig", "PS2_3_0_011126")
    for f in ("mwccps2.exe", "LMGR326B.dll"):
        shutil.copy(os.path.join(src, f), out)
    pe = PE(os.path.join(src, "mwccps2.exe"))
    data = bytearray(open(os.path.join(out, "mwccps2.exe"), "rb").read())
    name, va, vsize, raw, rsize = next(s for s in pe.sections if s[0] == ".text")
    text_va = pe.base + va
    cave = text_va + vsize + 0x10  # the padding up to the raw size
    cave_end = text_va + rsize
    if cave_arg:
        # VA:SIZE, the body of a function the compile never runs (CSOM_GenerateSCIObject,
        # 0x4ED520:0x600, is SOM support: C never reaches it)
        c, n = cave_arg.split(":")
        cave, cave_end = int(c, 16), int(c, 16) + int(n, 16)
    if cave_end - cave < 0x40:
        sys.exit("no room for a code cave")

    def off(a):
        return raw + a - text_va

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for spec in argv[1:]:
        va_s, fmt, args = spec.split("|")
        hva = int(va_s, 16)
        moved, n = [], 0
        for ins in md.disasm(pe.read(hva, 32), hva):
            if ins.mnemonic in ("call", "jmp") or ins.mnemonic.startswith("j"):
                sys.exit(f"0x{hva:x}: a branch in the moved instructions")
            moved.append(bytes(ins.bytes))
            n += ins.size
            if n >= 5:
                break
        fmt_bytes = fmt.encode().decode("unicode_escape").encode("latin1") + b"\0"
        code = bytearray()
        code += b"\x60\x9c"  # pushad; pushfd
        argl = [a for a in args.split(",") if a]
        # after pushad (32) and pushfd (4) the return address is at [esp+36] and argument N at
        # [esp+40+4N], plus 4 for every value pushed so far
        for k, a in enumerate(reversed(argl)):
            kind = "d"
            if a.endswith((".b", ".w")):
                a, kind = a[:-2], a[-1]
            parts = a.split("+")
            if parts[0] in REGS:
                # a register at the hook: pushad's save area (edi at [esp+4] .. eax at [esp+32])
                code += b"\x8b\x84\x24" + struct.pack("<I", REGS[parts[0]] + 4 * k)
            elif parts[0].startswith("sp"):
                # spOFF: the dword at the hooked instruction's esp + OFF (mid-function hooks)
                code += b"\x8b\x84\x24" + struct.pack("<I", 36 + int(parts[0][2:], 16) + 4 * k)
            elif parts[0].startswith("mem"):
                code += b"\xa1" + struct.pack("<I", int(parts[0][3:], 16))  # mov eax, [addr]
            else:
                idx = -1 if parts[0] == "ret" else int(parts[0][3:])  # ret: the return address
                code += b"\x8b\x84\x24" + struct.pack("<I", 40 + 4 * idx + 4 * k)  # mov eax, [esp+..]
            offs = [int(x, 16) for x in parts[1:]]
            for j, o in enumerate(offs):
                last = j == len(offs) - 1
                # a NULL pointer on the way gives 0 (test eax,eax; jz past the load)
                load = (
                    b"\x0f\xb6\x80"
                    if last and kind == "b"
                    else b"\x0f\xb7\x80"
                    if last and kind == "w"
                    else b"\x8b\x80"
                ) + struct.pack("<i", o)
                code += b"\x85\xc0\x74" + bytes([len(load)]) + load
            code += b"\x50"  # push eax
        fmt_va = None  # patched below
        code += b"\x68\0\0\0\0"  # push fmt
        fixup = len(code) - 4
        code += b"\xe8\0\0\0\0"  # call printf
        call_at = len(code) - 4
        code += b"\x81\xc4" + struct.pack("<I", 4 * (len(argl) + 1))  # add esp
        code += b"\x9d\x61"  # popfd; popad
        for m in moved:
            code += m
        code += b"\xe9\0\0\0\0"  # jmp back
        back_at = len(code) - 4
        fmt_va = cave + len(code)
        code += fmt_bytes
        struct.pack_into("<I", code, fixup, fmt_va)
        struct.pack_into("<i", code, call_at, PRINTF - (cave + call_at + 4))
        struct.pack_into("<i", code, back_at, (hva + n) - (cave + back_at + 4))
        if cave + len(code) > cave_end:
            sys.exit("the code cave is full")
        data[off(cave) : off(cave) + len(code)] = code
        jmp = b"\xe9" + struct.pack("<i", cave - (hva + 5)) + b"\x90" * (n - 5)
        data[off(hva) : off(hva) + n] = jmp
        cave = (cave + len(code) + 15) & ~15
    # the cave sits past the section's virtual size: grow it to the raw size
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    nsec = struct.unpack_from("<H", data, pe_off + 6)[0]
    optsize = struct.unpack_from("<H", data, pe_off + 20)[0]
    sh = pe_off + 24 + optsize
    for i in range(nsec):
        h = sh + 40 * i
        if data[h : h + 5] == b".text":
            struct.pack_into("<I", data, h + 8, max(struct.unpack_from("<I", data, h + 8)[0], rsize))
    open(os.path.join(out, "mwccps2.exe"), "wb").write(data)


if __name__ == "__main__":
    main()
